/*! \file TransferInterpolation.h
 *  \brief Optical-flow-based transfer interpolation algorithms (bilinear sampling,
 *  pyramid Horn–Schunck flow, and forward/backward flow warping). Used by
 *  T::TimeInterpolationMethod::Transfer.
 *
 *  A flow (u,v) from frame A to frame B means A(x,y) ~ B(x+u,y+v), in grid cells. */

#include <vector>
#include <algorithm>
#include <utility>

struct FlowField
{
    int w = 0, h = 0;
    std::vector<float> u;
    std::vector<float> v;
};

/************** Bilinear interpolation with clamping **************/
inline float bilinear(const std::vector<float> &img, int w, int h, float x, float y)
{
  x = std::clamp(x, 0.F, float(w - 1));
  y = std::clamp(y, 0.F, float(h - 1));

  int x0 = int(x);
  int y0 = int(y);
  int x1 = std::min(x0 + 1, w - 1);
  int y1 = std::min(y0 + 1, h - 1);

  float dx = x - x0;
  float dy = y - y0;

  float v00 = img[y0 * w + x0];
  float v01 = img[y1 * w + x0];
  float v10 = img[y0 * w + x1];
  float v11 = img[y1 * w + x1];

  float v0 = v00 * (1 - dy) + v01 * dy;
  float v1 = v10 * (1 - dy) + v11 * dy;

  return v0 * (1 - dx) + v1 * dx;
}

/************** Downsample by 2 (simple box) **************/
std::vector<float> downsample2(const std::vector<float> &src, int w, int h, int &outW, int &outH)
{
  outW = w / 2;
  outH = h / 2;
  std::vector<float> dst(outW * outH);
  for (int y = 0; y < outH; y++)
    for (int x = 0; x < outW; x++)
      dst[y * outW + x] = src[(y * 2) * w + (x * 2)];
  return dst;
}

/************** Image gradients (central differences) **************/
inline void compute_gradients(const std::vector<float> &A, const std::vector<float> &B, int w, int h, std::vector<float> &Ix, std::vector<float> &Iy, std::vector<float> &It)
{
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      int i = y * w + x;
      Ix[i] = 0.F;
      Iy[i] = 0.F;
      if (x > 0 && x < w - 1)
        Ix[i] = 0.5F * (A[i + 1] - A[i - 1] + B[i + 1] - B[i - 1]);
      if (y > 0 && y < h - 1)
        Iy[i] = 0.5F * (A[i + w] - A[i - w] + B[i + w] - B[i - w]);
      It[i] = B[i] - A[i];
    }
  }
}

/************** Average flow of the 4-neighbourhood of (x,y) **************/
inline void neighbour_average(const std::vector<float> &u, const std::vector<float> &v, int w, int h, int x, int y, float &u_avg, float &v_avg)
{
  int i = y * w + x;
  int count = 0;
  if (x > 0) {
    u_avg += u[i - 1];
    v_avg += v[i - 1];
    count++;
  }
  if (x < w - 1) {
    u_avg += u[i + 1];
    v_avg += v[i + 1];
    count++;
  }
  if (y > 0) {
    u_avg += u[i - w];
    v_avg += v[i - w];
    count++;
  }
  if (y < h - 1) {
    u_avg += u[i + w];
    v_avg += v[i + w];
    count++;
  }
  if (count > 0) {
    u_avg /= count;
    v_avg /= count;
  }
}

/************** Horn–Schunck optical flow at one resolution **************/
void horn_schunck_level(const std::vector<float> &A, const std::vector<float> &B, int w, int h, std::vector<float> &u, std::vector<float> &v, float alpha = 15.F, int iterations =
    100)
{
  int N = w * h;
  std::vector<float> Ix(N);
  std::vector<float> Iy(N);
  std::vector<float> It(N);

  // Gradients (central differences)
  compute_gradients(A, B, w, h, Ix, Iy, It);

  std::vector<float> u_new = u;
  std::vector<float> v_new = v;
  float alpha2 = alpha * alpha;

  for (int it = 0; it < iterations; it++) {
    for (int y = 0; y < h; y++) {
      for (int x = 0; x < w; x++) {
        int i = y * w + x;
        float u_avg = 0.F;
        float v_avg = 0.F;
        neighbour_average(u, v, w, h, x, y, u_avg, v_avg);
        float P = Ix[i] * u_avg + Iy[i] * v_avg + It[i];
        float D = alpha2 + Ix[i] * Ix[i] + Iy[i] * Iy[i];
        u_new[i] = u_avg - Ix[i] * P / D;
        v_new[i] = v_avg - Iy[i] * P / D;
      }
    }
    u.swap(u_new);
    v.swap(v_new);
  }
}

/************** Build Gaussian pyramid (no blur for simplicity) **************/
struct Pyramid
{
    std::vector<std::vector<float>> levels;
    std::vector<int> W, H;
};

Pyramid build_pyramid(const std::vector<float> &base, int w, int h, int levels)
{
  Pyramid P;
  P.levels.push_back(base);
  P.W.push_back(w);
  P.H.push_back(h);
  for (int i = 1; i < levels; i++) {
    // A small image cannot be halved any more: the pyramid gets fewer levels
    if (P.W.back() < 4 || P.H.back() < 4)
      break;
    int nw = 0;
    int nh = 0;
    auto ds = downsample2(P.levels.back(), P.W.back(), P.H.back(), nw, nh);
    P.levels.push_back(std::move(ds));
    P.W.push_back(nw);
    P.H.push_back(nh);
  }
  return P;
}

/************** Upscale flow by 2 **************/
void upscale_flow(FlowField &F, int newW, int newH)
{
  std::vector<float> u2(newW * newH);
  std::vector<float> v2(newW * newH);
  for (int y = 0; y < newH; y++) {
    for (int x = 0; x < newW; x++) {
      float uf = bilinear(F.u, F.w, F.h, x / 2.F, y / 2.F) * 2.F;
      float vf = bilinear(F.v, F.w, F.h, x / 2.F, y / 2.F) * 2.F;
      u2[y * newW + x] = uf;
      v2[y * newW + x] = vf;
    }
  }
  F.w = newW;
  F.h = newH;
  F.u.swap(u2);
  F.v.swap(v2);
}

/************** Warp image with flow **************/
std::vector<float> warp_with_flow(const std::vector<float> &img, const FlowField &flow, float t, int iw, int ih)
{
  std::vector<float> out(flow.w * flow.h);
  for (int i = 0; i < flow.w * flow.h; i++) {
    int x = i % flow.w;
    int y = i / flow.w;
    float nx = x + flow.u[i] * t;
    float ny = y + flow.v[i] * t;
    nx = std::clamp(nx, 0.F, float(iw - 1));
    ny = std::clamp(ny, 0.F, float(ih - 1));
    out[i] = bilinear(img, iw, ih, nx, ny);
  }
  return out;
}

/************** Pyramid optical flow **************/
FlowField pyramid_optical_flow(const std::vector<float> &A, const std::vector<float> &B, int w, int h, int levels = 4)
{
  Pyramid PA = build_pyramid(A, w, h, levels);
  Pyramid PB = build_pyramid(B, w, h, levels);
  int L = static_cast<int>(PA.levels.size()) - 1;
  FlowField flow;
  flow.w = PA.W[L];
  flow.h = PA.H[L];
  flow.u.assign(flow.w * flow.h, 0.F);
  flow.v.assign(flow.w * flow.h, 0.F);

  for (int lvl = L; lvl >= 0; lvl--) {
    if (lvl != L)
      upscale_flow(flow, PA.W[lvl], PA.H[lvl]);
    // Bring B back towards A with the flow found so far, and solve for the remaining
    // motion only. Warping A by +flow would move it further away from B instead.
    auto Bwarp = warp_with_flow(PB.levels[lvl], flow, 1.F, PA.W[lvl], PA.H[lvl]);
    std::vector<float> du(flow.u.size(), 0.F);
    std::vector<float> dv(flow.v.size(), 0.F);
    horn_schunck_level(PA.levels[lvl], Bwarp, PA.W[lvl], PA.H[lvl], du, dv);
    for (std::size_t i = 0; i < du.size(); i++) {
      flow.u[i] += du[i];
      flow.v[i] += dv[i];
    }
  }
  return flow;
}

/************** Bidirectional interpolation **************/
std::vector<float> transferInterpolation(const std::vector<float> &A, const std::vector<float> &B, int w, int h, float t)
{
  FlowField flow_f = pyramid_optical_flow(A, B, w, h);
  FlowField flow_b = pyramid_optical_flow(B, A, w, h);

  std::vector<float> result(w * h);
  for (int i = 0; i < w * h; i++) {
    int x = i % w;
    int y = i / w;
    // The point that is at (x,y) at time t came from (x,y) - t * flow in A
    float nx_f = x - flow_f.u[i] * t;
    float ny_f = y - flow_f.v[i] * t;
    float val_f = bilinear(A, w, h, nx_f, ny_f);

    float nx_b = x - flow_b.u[i] * (1 - t);
    float ny_b = y - flow_b.v[i] * (1 - t);
    float val_b = bilinear(B, w, h, nx_b, ny_b);

    result[i] = val_f * (1 - t) + val_b * t;
  }
  return result;
}
