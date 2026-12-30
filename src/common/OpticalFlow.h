// Motion-based time interpolation of gridded weather fields.
//
// Standalone: needs only the C++17 standard library, so the same file builds
// natively and to WebAssembly, and serves as the reference for a shader version.
//
// Conventions: grids are row-major, index = y * w + x. A missing value is NaN.
// A flow field (u, v) between frames A and B means A(x, y) ~ B(x + u, y + v),
// with u and v in grid cells of the data. The flow field itself may be coarser
// than the data: motion is smooth, so it is estimated and stored at reduced
// resolution and sampled bilinearly, exactly as a GPU samples a texture.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace Flow
{
struct Field
{
  int w = 0;  // size of the flow grid, which may be smaller than the data grid
  int h = 0;
  std::vector<float> u;  // in cells of the data grid
  std::vector<float> v;
  // Optional confidence, 0...1, set by set_confidence(). Where it is low the
  // interpolation falls back to linear blending. Empty means 1 everywhere.
  std::vector<float> confidence;
};

struct Options
{
  // Smoothness weight, relative to the typical gradient of each pyramid level.
  // Unit-free: the same value works for hPa, K, mm/h and dBZ.
  float alpha = 1.0F;
  // Coarsest pyramid level has its shorter side at least this long.
  int min_size = 12;
  // Warps (linearisations) per pyramid level.
  int warps = 3;
  // Jacobi iterations per warp.
  int iterations = 60;
  // Gaussian pre-blur of the finest level, in grid cells. 0 disables.
  float presmooth = 1.0F;
  // Finest pyramid level used for estimation: 0 = full resolution, 1 = half...
  // The motion of smooth fields can be estimated on a coarse grid.
  int finest_level = 0;
  // Interpolate with both the forward and the backward flow.
  bool symmetric = true;
  // Tolerance of the forward-backward check, see set_confidence(). 0 disables
  // the check. Needs `symmetric`. Off by default: in the drop-frame tests the
  // fallback to linear blending cost more than it saved (flow/RESULTS.md).
  float consistency = 0.F;
  // Smoothness length, in grid cells, of an additive change field estimated
  // together with the motion: A(x) + c(x) ~ B(x + u). It takes up changes that
  // are not motion (deepening, diurnal cycle), which otherwise turn into
  // spurious flow where the gradient is weak. 0 disables.
  float change_scale = 0.F;
  // Remove scales longer than this many grid cells before estimating the
  // motion (the field minus its blur). 0 disables.
  float highpass = 0.F;
};

namespace detail
{
using Grid = std::vector<float>;

inline float sample(const Grid &img, int w, int h, float x, float y)
{
  x = std::clamp(x, 0.F, float(w - 1));
  y = std::clamp(y, 0.F, float(h - 1));
  const int x0 = int(x);
  const int y0 = int(y);
  const int x1 = std::min(x0 + 1, w - 1);
  const int y1 = std::min(y0 + 1, h - 1);
  const float dx = x - x0;
  const float dy = y - y0;
  const float a = img[y0 * w + x0] * (1 - dx) + img[y0 * w + x1] * dx;
  const float b = img[y1 * w + x0] * (1 - dx) + img[y1 * w + x1] * dx;
  return a * (1 - dy) + b * dy;
}

// Separable 1-2-1 blur with replicated borders, applied `passes` times.
// Each pass has a variance of 0.5 cells^2.
inline void blur121(Grid &g, int w, int h, int passes)
{
  Grid tmp(g.size());
  for (int p = 0; p < passes; p++)
  {
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++)
      {
        const int i = y * w + x;
        const float l = g[x > 0 ? i - 1 : i];
        const float r = g[x < w - 1 ? i + 1 : i];
        tmp[i] = 0.25F * (l + 2 * g[i] + r);
      }
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++)
      {
        const int i = y * w + x;
        const float a = tmp[y > 0 ? i - w : i];
        const float b = tmp[y < h - 1 ? i + w : i];
        g[i] = 0.25F * (a + 2 * tmp[i] + b);
      }
  }
}

// Halve a grid with a 2x2 box average. Odd trailing rows and columns are dropped.
inline Grid halve(const Grid &g, int w, int h, int &nw, int &nh)
{
  nw = w / 2;
  nh = h / 2;
  Grid out(static_cast<std::size_t>(nw) * nh);
  for (int y = 0; y < nh; y++)
    for (int x = 0; x < nw; x++)
    {
      const int i = (2 * y) * w + 2 * x;
      out[y * nw + x] = 0.25F * (g[i] + g[i + 1] + g[i + w] + g[i + w + 1]);
    }
  return out;
}

// Replace NaN by a smooth extension of the valid values (pull-push), and
// return the validity mask (1 = valid, 0 = was missing).
inline Grid fill_missing(Grid &g, int w, int h)
{
  const std::size_t n = g.size();
  Grid mask(n, 1.F);
  bool any = false;
  for (std::size_t i = 0; i < n; i++)
    if (std::isnan(g[i]))
    {
      mask[i] = 0.F;
      g[i] = 0.F;
      any = true;
    }
  if (!any)
    return mask;

  // Pull: weighted averages down the pyramid
  std::vector<Grid> vals{g};
  std::vector<Grid> wgts{mask};
  std::vector<int> W{w};
  std::vector<int> H{h};
  while (W.back() > 1 || H.back() > 1)
  {
    const int cw = W.back();
    const int ch = H.back();
    const int nw = (cw + 1) / 2;
    const int nh = (ch + 1) / 2;
    Grid nv(static_cast<std::size_t>(nw) * nh, 0.F);
    Grid nwgt(nv.size(), 0.F);
    const Grid &cv = vals.back();
    const Grid &cwgt = wgts.back();
    for (int y = 0; y < ch; y++)
      for (int x = 0; x < cw; x++)
      {
        const int i = y * cw + x;
        const int j = (y / 2) * nw + x / 2;
        nv[j] += cv[i] * cwgt[i];
        nwgt[j] += cwgt[i];
      }
    for (std::size_t j = 0; j < nv.size(); j++)
      if (nwgt[j] > 0)
      {
        nv[j] /= nwgt[j];
        nwgt[j] = 1.F;
      }
    vals.push_back(std::move(nv));
    wgts.push_back(std::move(nwgt));
    W.push_back(nw);
    H.push_back(nh);
  }
  // Push: fill holes from the coarser level
  for (int l = static_cast<int>(vals.size()) - 2; l >= 0; l--)
  {
    const int cw = W[l];
    const int ch = H[l];
    for (int y = 0; y < ch; y++)
      for (int x = 0; x < cw; x++)
      {
        const int i = y * cw + x;
        if (wgts[l][i] == 0.F)
          vals[l][i] = sample(vals[l + 1], W[l + 1], H[l + 1], x * 0.5F - 0.25F, y * 0.5F - 0.25F);
      }
  }
  for (std::size_t i = 0; i < n; i++)
    if (mask[i] == 0.F)
      g[i] = vals[0][i];
  return mask;
}

struct Level
{
  int w = 0;
  int h = 0;
  Grid a;
  Grid b;
  Grid weight;  // data term weight, 0 where either frame was missing
};

// One linearisation: update (u, v) given the frames of one pyramid level.
inline void solve_level(
    const Level &lv, Grid &u, Grid &v, Grid &c, float change_scale, const Options &opt)
{
  const int w = lv.w;
  const int h = lv.h;
  const std::size_t n = static_cast<std::size_t>(w) * h;
  Grid bw(n);
  Grid ix(n);
  Grid iy(n);
  Grid it(n);
  Grid u0;
  Grid v0;
  Grid un(n);
  Grid vn(n);
  Grid cn(n);
  const bool change = change_scale > 0;
  // 1 / (smoothness weight of the change field), relative to that of the flow
  const float cinv = change ? 1.F / (change_scale * change_scale) : 0.F;

  for (int warp = 0; warp < opt.warps; warp++)
  {
    // Warp B towards A with the current flow
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++)
      {
        const int i = y * w + x;
        bw[i] = sample(lv.b, w, h, x + u[i], y + v[i]);
      }

    // Derivatives, and the typical gradient that makes alpha unit-free
    double g2 = 0;
    double gw = 0;
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++)
      {
        const int i = y * w + x;
        const int l = x > 0 ? i - 1 : i;
        const int r = x < w - 1 ? i + 1 : i;
        const int t = y > 0 ? i - w : i;
        const int d = y < h - 1 ? i + w : i;
        const float sx = (r - l == 2) ? 0.25F : 0.5F;
        const float sy = (d - t == 2 * w) ? 0.25F : 0.5F;
        ix[i] = sx * (lv.a[r] - lv.a[l] + bw[r] - bw[l]);
        iy[i] = sy * (lv.a[d] - lv.a[t] + bw[d] - bw[t]);
        it[i] = bw[i] - lv.a[i];
        // Gradient-weighted mean of the squared gradient: the typical
        // gradient where there is structure, whatever share of the grid is
        // featureless (dry areas in radar data).
        const double q = ix[i] * ix[i] + iy[i] * iy[i];
        g2 += lv.weight[i] * q * q;
        gw += lv.weight[i] * q;
      }
    if (gw <= 0 || g2 <= 0)
      return;  // nothing to track
    const float a2 = opt.alpha * opt.alpha * static_cast<float>(g2 / gw);

    u0 = u;
    v0 = v;
    for (int iter = 0; iter < opt.iterations; iter++)
    {
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
        {
          const int i = y * w + x;
          const int l = x > 0 ? i - 1 : i;
          const int r = x < w - 1 ? i + 1 : i;
          const int t = y > 0 ? i - w : i;
          const int d = y < h - 1 ? i + w : i;
          const float ua = 0.25F * (u[l] + u[r] + u[t] + u[d]);
          const float va = 0.25F * (v[l] + v[r] + v[t] + v[d]);
          const float wgt = lv.weight[i];
          float p = ix[i] * (ua - u0[i]) + iy[i] * (va - v0[i]) + it[i];
          float den = a2 + wgt * (ix[i] * ix[i] + iy[i] * iy[i]);
          if (change)
          {
            // The change field is scaled so that its smoothness weight is a2 too
            const float ca = 0.25F * (c[l] + c[r] + c[t] + c[d]);
            p -= ca;
            den += wgt * a2 * cinv;
            cn[i] = ca + wgt * a2 * cinv * p / den;
          }
          un[i] = ua - wgt * ix[i] * p / den;
          vn[i] = va - wgt * iy[i] * p / den;
        }
      u.swap(un);
      v.swap(vn);
      if (change)
        c.swap(cn);
    }
  }
}

inline void upscale(Grid &u, Grid &v, Grid &c, int w, int h, int nw, int nh)
{
  Grid u2(static_cast<std::size_t>(nw) * nh);
  Grid v2(u2.size());
  Grid c2(u2.size());
  const float fx = float(w) / nw;
  const float fy = float(h) / nh;
  for (int y = 0; y < nh; y++)
    for (int x = 0; x < nw; x++)
    {
      const float sx = (x + 0.5F) * fx - 0.5F;
      const float sy = (y + 0.5F) * fy - 0.5F;
      u2[y * nw + x] = sample(u, w, h, sx, sy) / fx;
      v2[y * nw + x] = sample(v, w, h, sx, sy) / fy;
      c2[y * nw + x] = sample(c, w, h, sx, sy);
    }
  u.swap(u2);
  v.swap(v2);
  c.swap(c2);
}

// Subtract a wide blur: keeps scales shorter than about `scale` cells.
inline void highpass(Grid &g, int w, int h, float scale)
{
  // Blur on a reduced grid, since the 1-2-1 passes needed grow with scale^2
  Grid low = g;
  int lw = w;
  int lh = h;
  float s = scale;
  while (s > 4 && std::min(lw, lh) >= 8)
  {
    int nw = 0;
    int nh = 0;
    low = halve(low, lw, lh, nw, nh);
    lw = nw;
    lh = nh;
    s /= 2;
  }
  blur121(low, lw, lh, std::max(1, int(std::lround(2 * s * s))));
  const float fx = float(lw) / w;
  const float fy = float(lh) / h;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      g[y * w + x] -= sample(low, lw, lh, (x + 0.5F) * fx - 0.5F, (y + 0.5F) * fy - 0.5F);
}
}  // namespace detail

// Settings for a grid of the given size when nothing else is known about the
// data. They are the ones the drop-frame tests were run with:
//  - the motion is estimated on a grid whose shorter side is about 200 to 400
//    cells, which loses little and keeps the cost down;
//  - the change field is smooth over 5 per cent of the shorter side.
inline Options defaults(int w, int h)
{
  Options opt;
  const int side = std::min(w, h);
  opt.alpha = 3.F;
  opt.finest_level = 0;
  while ((side >> (opt.finest_level + 1)) >= 190)
    opt.finest_level++;
  opt.change_scale = std::max(4.F, 0.05F * float(side));
  return opt;
}

// Estimate the motion from frame A to frame B. Missing values are NaN.
// The result has the resolution of pyramid level Options::finest_level.
inline Field estimate(
    const std::vector<float> &A, const std::vector<float> &B, int w, int h, const Options &opt = {})
{
  using detail::Grid;
  using detail::Level;

  Field f;
  if (w < 2 || h < 2)
  {
    f.w = 1;
    f.h = 1;
    f.u.assign(1, 0.F);
    f.v.assign(1, 0.F);
    return f;
  }

  Level base;
  base.w = w;
  base.h = h;
  base.a = A;
  base.b = B;
  const Grid ma = detail::fill_missing(base.a, w, h);
  const Grid mb = detail::fill_missing(base.b, w, h);
  base.weight.resize(ma.size());
  for (std::size_t i = 0; i < ma.size(); i++)
    base.weight[i] = ma[i] * mb[i];

  if (opt.highpass > 0)
  {
    detail::highpass(base.a, w, h, opt.highpass);
    detail::highpass(base.b, w, h, opt.highpass);
  }
  if (opt.presmooth > 0)
  {
    const int passes = std::max(1, int(std::lround(2 * opt.presmooth * opt.presmooth)));
    detail::blur121(base.a, w, h, passes);
    detail::blur121(base.b, w, h, passes);
  }

  std::vector<Level> pyr;
  pyr.push_back(std::move(base));
  while (std::min(pyr.back().w, pyr.back().h) / 2 >= opt.min_size)
  {
    const Level &p = pyr.back();
    Level n;
    n.a = detail::halve(p.a, p.w, p.h, n.w, n.h);
    n.b = detail::halve(p.b, p.w, p.h, n.w, n.h);
    n.weight = detail::halve(p.weight, p.w, p.h, n.w, n.h);
    pyr.push_back(std::move(n));
  }

  const int top = static_cast<int>(pyr.size()) - 1;
  const int finest = std::clamp(opt.finest_level, 0, top);
  Grid u(static_cast<std::size_t>(pyr[top].w) * pyr[top].h, 0.F);
  Grid v(u.size(), 0.F);
  Grid c(u.size(), 0.F);
  for (int l = top; l >= finest; l--)
  {
    if (l != top)
      detail::upscale(u, v, c, pyr[l + 1].w, pyr[l + 1].h, pyr[l].w, pyr[l].h);
    const float cs = opt.change_scale * float(pyr[l].w) / float(w);
    detail::solve_level(pyr[l], u, v, c, cs, opt);
  }
  // From cells of the finest level used to cells of the data grid
  const float sx = float(w) / float(pyr[finest].w);
  const float sy = float(h) / float(pyr[finest].h);
  for (auto &val : u)
    val *= sx;
  for (auto &val : v)
    val *= sy;
  f.w = pyr[finest].w;
  f.h = pyr[finest].h;
  f.u.swap(u);
  f.v.swap(v);
  return f;
}

// Forward-backward check: following the forward motion and then the backward
// motion should lead back to the starting point. Where it does not, the
// motion is not trustworthy (features appearing, disappearing or entering
// from the edge of the domain), and the confidence is lowered so that
// interpolate() blends linearly there.
//
// tolerance is the mismatch, as a fraction of the larger of the motion and
// one flow cell, at which the confidence has dropped to exp(-1).
inline void set_confidence(Field &fwd, Field &bwd, int w, int h, float tolerance = 0.5F)
{
  using detail::sample;
  const auto compute = [w, h, tolerance](Field &f, const Field &g)
  {
    f.confidence.assign(f.u.size(), 1.F);
    const float cx = float(w) / float(f.w);  // data cells per flow cell
    const float cy = float(h) / float(f.h);
    for (int y = 0; y < f.h; y++)
      for (int x = 0; x < f.w; x++)
      {
        const std::size_t i = static_cast<std::size_t>(y) * f.w + x;
        // Where the motion leads to, in cells of the other flow grid
        const float tx = (x + 0.5F) + f.u[i] / cx;
        const float ty = (y + 0.5F) + f.v[i] / cy;
        const float gx = tx * float(g.w) / float(f.w) - 0.5F;
        const float gy = ty * float(g.h) / float(f.h) - 0.5F;
        const float du = f.u[i] + sample(g.u, g.w, g.h, gx, gy);
        const float dv = f.v[i] + sample(g.v, g.w, g.h, gx, gy);
        const float mismatch = std::hypot(du, dv);
        const float scale =
            tolerance * std::max(std::hypot(f.u[i], f.v[i]), std::max(cx, cy));
        const float r = mismatch / scale;
        f.confidence[i] = std::exp(-r * r);
      }
    // The check is noisy cell by cell
    detail::blur121(f.confidence, f.w, f.h, 2);
  };
  compute(fwd, bwd);
  compute(bwd, fwd);
}

// Interpolate between A (t = 0) and B (t = 1) along given motion fields.
// `fwd` is the motion from A to B. `bwd`, the motion from B to A, may be
// empty, in which case only the forward motion is used.
// A value is missing (NaN) where either source sample is missing, except at
// t <= 0 and t >= 1, which return the frames as they are.
inline std::vector<float> interpolate(const std::vector<float> &A,
                                      const std::vector<float> &B,
                                      int w,
                                      int h,
                                      float t,
                                      const Field &fwd,
                                      const Field &bwd = {})
{
  using detail::sample;
  // The frames themselves at the ends, also where the other frame is missing
  if (t <= 0)
    return A;
  if (t >= 1)
    return B;
  const std::size_t n = static_cast<std::size_t>(w) * h;
  std::vector<float> out(n);
  const bool both = !bwd.u.empty();

  // Flow lookup at a position given in data cells, texture style: cell centres
  // of the flow grid map to cell centres of the data grid.
  const auto motion = [w, h](const Field &f, float x, float y, float &fu, float &fv)
  {
    const float gx = (x + 0.5F) * float(f.w) / float(w) - 0.5F;
    const float gy = (y + 0.5F) * float(f.h) / float(h) - 0.5F;
    fu = sample(f.u, f.w, f.h, gx, gy);
    fv = sample(f.v, f.w, f.h, gx, gy);
  };
  const auto confidence = [w, h](const Field &f, float x, float y)
  {
    if (f.confidence.empty())
      return 1.F;
    const float gx = (x + 0.5F) * float(f.w) / float(w) - 0.5F;
    const float gy = (y + 0.5F) * float(f.h) / float(h) - 0.5F;
    return sample(f.confidence, f.w, f.h, gx, gy);
  };

  // Sampling a grid with NaN spreads the NaN to the neighbours, which is the
  // conservative behaviour wanted for the result mask.
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
    {
      const std::size_t i = static_cast<std::size_t>(y) * w + x;

      // Find the point of A that has moved to (x, y) at time t
      float px = x;
      float py = y;
      float fu = 0;
      float fv = 0;
      for (int k = 0; k < 3; k++)
      {
        motion(fwd, px, py, fu, fv);
        px = x - t * fu;
        py = y - t * fv;
      }
      motion(fwd, px, py, fu, fv);
      const float lin = (1 - t) * A[i] + t * B[i];
      float val = (1 - t) * sample(A, w, h, px, py) + t * sample(B, w, h, px + fu, py + fv);
      const float cf = confidence(fwd, px, py);
      val = cf * val + (1 - cf) * lin;

      if (both)
      {
        // And the point of B that will have come from (x, y)
        float qx = x;
        float qy = y;
        float bu = 0;
        float bv = 0;
        for (int k = 0; k < 3; k++)
        {
          motion(bwd, qx, qy, bu, bv);
          qx = x - (1 - t) * bu;
          qy = y - (1 - t) * bv;
        }
        motion(bwd, qx, qy, bu, bv);
        float val2 = (1 - t) * sample(A, w, h, qx + bu, qy + bv) + t * sample(B, w, h, qx, qy);
        const float cb = confidence(bwd, qx, qy);
        val2 = cb * val2 + (1 - cb) * lin;
        // The forward estimate is exact at t = 0 and the backward one at t = 1
        val = (1 - t) * val + t * val2;
      }
      out[i] = val;
    }
  return out;
}

// Convenience: estimate the motion and interpolate one intermediate frame.
inline std::vector<float> interpolate(const std::vector<float> &A,
                                      const std::vector<float> &B,
                                      int w,
                                      int h,
                                      float t,
                                      const Options &opt = {})
{
  Field fwd = estimate(A, B, w, h, opt);
  if (!opt.symmetric)
    return interpolate(A, B, w, h, t, fwd);
  Field bwd = estimate(B, A, w, h, opt);
  if (opt.consistency > 0)
    set_confidence(fwd, bwd, w, h, opt.consistency);
  return interpolate(A, B, w, h, t, fwd, bwd);
}

// Plain linear blending, the method this module replaces.
inline std::vector<float> linear(const std::vector<float> &A, const std::vector<float> &B, float t)
{
  std::vector<float> out(A.size());
  for (std::size_t i = 0; i < A.size(); i++)
    out[i] = (1 - t) * A[i] + t * B[i];
  return out;
}

}  // namespace Flow
