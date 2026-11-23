#!/bin/sh
# Generates the NetCDF fixture of OtherFormatsTest (needs ncgen). The grid-files GeoTIFF
# reader only reads FMI GeoTIFFs with private metadata tags, so it has no fixture here.
# The values are a known function of the grid position, see OtherFormatsTest.cpp.
set -e
cd "$(dirname "$0")"

# ---- NetCDF classic: t2m(time,lat,lon), lat 60..65 step 1, lon 20..27 step 1, 2 times ----
python3 - <<'PY'
nt, nlat, nlon = 2, 6, 8
vals = []
for t in range(nt):
    for j in range(nlat):
        for i in range(nlon):
            vals.append("%.2f" % (270 + t * 5 + j * 1.5 + i * 0.25))
with open("netcdf_latlon.cdl", "w") as f:
    f.write("""netcdf netcdf_latlon {
dimensions:
  time = 2 ;
  lat = 6 ;
  lon = 8 ;
variables:
  double time(time) ;
    time:units = "hours since 2026-01-01 00:00:00" ;
    time:standard_name = "time" ;
  float lat(lat) ;
    lat:units = "degrees_north" ;
    lat:standard_name = "latitude" ;
  float lon(lon) ;
    lon:units = "degrees_east" ;
    lon:standard_name = "longitude" ;
  float t2m(time, lat, lon) ;
    t2m:units = "K" ;
    t2m:standard_name = "air_temperature" ;
    t2m:long_name = "2 metre temperature" ;
data:
  time = 0, 6 ;
  lat = 60, 61, 62, 63, 64, 65 ;
  lon = 20, 21, 22, 23, 24, 25, 26, 27 ;
  t2m = %s ;
}
""" % ", ".join(vals))
PY
ncgen -k classic -o netcdf_latlon.nc netcdf_latlon.cdl

# ---- NetCDF classic with packed values and fractional time steps: q(time,lat,lon) on the same
# ---- grid, time in days (0 and 0.25), packed value 1000*t + 100*j + 10*i ----
python3 - <<'PY'
nt, nlat, nlon = 2, 6, 8
vals = []
for t in range(nt):
    for j in range(nlat):
        for i in range(nlon):
            vals.append("%d" % (1000 * t + 100 * j + 10 * i))
with open("netcdf_packed.cdl", "w") as f:
    f.write("""netcdf netcdf_packed {
dimensions:
  time = 2 ;
  lat = 6 ;
  lon = 8 ;
variables:
  double time(time) ;
    time:units = "days since 2026-01-01 00:00:00" ;
    time:standard_name = "time" ;
  float lat(lat) ;
    lat:units = "degrees_north" ;
    lat:standard_name = "latitude" ;
  float lon(lon) ;
    lon:units = "degrees_east" ;
    lon:standard_name = "longitude" ;
  short q(time, lat, lon) ;
    q:units = "kg kg-1" ;
    q:standard_name = "specific_humidity" ;
    q:long_name = "Specific humidity" ;
    q:scale_factor = 2.5e-07 ;
    q:add_offset = 0.005 ;
data:
  time = 0, 0.25 ;
  lat = 60, 61, 62, 63, 64, 65 ;
  lon = 20, 21, 22, 23, 24, 25, 26, 27 ;
  q = %s ;
}
""" % ", ".join(vals))
PY
ncgen -k classic -o netcdf_packed.nc netcdf_packed.cdl

# ---- NetCDF classic with levels: t(time,level,lat,lon) on the same grid, 2 times and 3 levels,
# ---- value 200 + 20*t + 5*l + j + 0.1*i ----
python3 - <<'PY'
nt, nl, nlat, nlon = 2, 3, 6, 8
vals = []
for t in range(nt):
    for l in range(nl):
        for j in range(nlat):
            for i in range(nlon):
                vals.append("%.1f" % (200 + 20 * t + 5 * l + j + 0.1 * i))
with open("netcdf_levels.cdl", "w") as f:
    f.write("""netcdf netcdf_levels {
dimensions:
  time = 2 ;
  level = 3 ;
  lat = 6 ;
  lon = 8 ;
variables:
  double time(time) ;
    time:units = "hours since 2026-01-01 00:00:00" ;
    time:standard_name = "time" ;
  float level(level) ;
    level:units = "hPa" ;
    level:standard_name = "air_pressure" ;
    level:positive = "down" ;
  float lat(lat) ;
    lat:units = "degrees_north" ;
    lat:standard_name = "latitude" ;
  float lon(lon) ;
    lon:units = "degrees_east" ;
    lon:standard_name = "longitude" ;
  float t(time, level, lat, lon) ;
    t:units = "K" ;
    t:standard_name = "air_temperature" ;
    t:long_name = "Temperature" ;
data:
  time = 0, 6 ;
  level = 850, 700, 500 ;
  lat = 60, 61, 62, 63, 64, 65 ;
  lon = 20, 21, 22, 23, 24, 25, 26, 27 ;
  t = %s ;
}
""" % ", ".join(vals))
PY
ncgen -k classic -o netcdf_levels.nc netcdf_levels.cdl

# ---- NetCDF classic with an unlimited time dimension (record variables): the t2m of
# ---- netcdf_latlon and a second record variable, 3 times 6 hours apart ----
python3 - <<'PY'
nt, nlat, nlon = 3, 6, 8
vals = []
vals2 = []
for t in range(nt):
    for j in range(nlat):
        for i in range(nlon):
            vals.append("%.2f" % (270 + t * 5 + j * 1.5 + i * 0.25))
            vals2.append("%.1f" % (1000 + t * 10 + j + i * 0.1))
with open("netcdf_record.cdl", "w") as f:
    f.write("""netcdf netcdf_record {
dimensions:
  time = UNLIMITED ;
  lat = 6 ;
  lon = 8 ;
variables:
  double time(time) ;
    time:units = "hours since 2026-01-01 00:00:00" ;
    time:standard_name = "time" ;
  float lat(lat) ;
    lat:units = "degrees_north" ;
    lat:standard_name = "latitude" ;
  float lon(lon) ;
    lon:units = "degrees_east" ;
    lon:standard_name = "longitude" ;
  float t2m(time, lat, lon) ;
    t2m:units = "K" ;
    t2m:standard_name = "air_temperature" ;
    t2m:long_name = "2 metre temperature" ;
  float msl(time, lat, lon) ;
    msl:units = "hPa" ;
    msl:standard_name = "air_pressure_at_sea_level" ;
    msl:long_name = "Mean sea level pressure" ;
data:
  time = 0, 6, 12 ;
  lat = 60, 61, 62, 63, 64, 65 ;
  lon = 20, 21, 22, 23, 24, 25, 26, 27 ;
  t2m = %s ;
  msl = %s ;
}
""" % (", ".join(vals), ", ".join(vals2)))
PY
ncgen -k classic -o netcdf_record.nc netcdf_record.cdl
