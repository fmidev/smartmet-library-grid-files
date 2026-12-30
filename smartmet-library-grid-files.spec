%define DIRNAME grid-files
%define LIBNAME smartmet-%{DIRNAME}
%define SPECNAME smartmet-library-%{DIRNAME}
%define smartmet_fmt_min 12.0.0
%define smartmet_fmt_max 13.0.0
%define smartmet_fmt fmt-libs >= %{smartmet_fmt_min}, fmt-libs < %{smartmet_fmt_max}
%define smartmet_fmt_devel fmt-devel >= %{smartmet_fmt_min}, fmt-devel < %{smartmet_fmt_max}

Summary: grid file handling library
Name: %{SPECNAME}
Version: 26.12.30
Release: 1%{?dist}.fmi
License: MIT
Group: Development/Libraries
URL: https://github.com/fmidev/smartmet-library-grid-files
Source0: %{name}.tar.gz
BuildRoot: %{_tmppath}/%{name}-%{version}-%{release}-root-%(%{__id_u} -n)

# https://fedoraproject.org/wiki/Changes/Broken_RPATH_will_fail_rpmbuild
%global __brp_check_rpaths %{nil}

%if 0%{?rhel} && 0%{rhel} < 9
%define smartmet_boost boost169
%else
%define smartmet_boost boost
%endif

BuildRequires: rpm-build
BuildRequires: %{smartmet_fmt_devel}
BuildRequires: smartmet-utils-devel >= 26.11.9
BuildRequires: smartmet-library-newbase-devel >= 26.12.3
BuildRequires: smartmet-library-spine-devel >= 26.12.3
BuildRequires: smartmet-library-macgyver-devel >= 26.12.3
BuildRequires: smartmet-library-trax-devel >= 26.12.3
BuildRequires: %{smartmet_boost}-devel
BuildRequires: gcc-c++
BuildRequires: gdal312-devel
BuildRequires: geos313-devel
BuildRequires: libwebp13-devel >= 1.3.2
BuildRequires: make
BuildRequires: libaec-devel
BuildRequires: libcurl-devel
BuildRequires: libjpeg-devel
BuildRequires: libjpeg-turbo-devel
BuildRequires: libpng-devel
BuildRequires: openjpeg2-devel
BuildRequires: openssl-devel
Provides: %{SPECNAME}
Requires: %{smartmet_boost}-iostreams
Requires: %{smartmet_fmt}
Requires: %{smartmet_boost}-regex
Requires: %{smartmet_boost}-system
Requires: %{smartmet_boost}-thread
Requires: gdal312-libs
Requires: geos313
Requires: libaec
Requires: libcurl
Requires: openjpeg2
Requires: libwebp13 >= 1.3.2
Requires: smartmet-library-newbase >= 26.12.3
Requires: smartmet-library-macgyver >= 26.12.3
Requires: smartmet-library-spine >= 26.12.3
Requires: smartmet-library-trax >= 26.12.3
Requires: smartmet-topography-data >= 1.0.0
#TestRequires: %{smartmet_boost}-devel
#TestRequires: %{smartmet_fmt_devel}
#TestRequires: gcc-c++
#TestRequires: make
#TestRequires: gdal312-devel
#TestRequires: geos313-devel
#TestRequires: libwebp13-devel >= 1.3.2
#TestRequires: smartmet-library-macgyver-devel >= 26.12.3
#TestRequires: smartmet-library-newbase-devel >= 26.12.3
#TestRequires: smartmet-library-spine-devel >= 26.12.3
#TestRequires: smartmet-library-trax-devel >= 26.12.3
#TestRequires: smartmet-test-data >= 26.10.30
#TestRequires: smartmet-qdtools-test-data >= 26.11.3

%description
FMI Grid File handling library

%prep
rm -rf $RPM_BUILD_ROOT

%setup -q -n %{SPECNAME}

%build
make %{_smp_mflags}

%install
%makeinstall

%clean
rm -rf $RPM_BUILD_ROOT

%post -p /sbin/ldconfig
%postun -p /sbin/ldconfig

%files
%defattr(0775,root,root,0775)
%{_libdir}/libsmartmet-%{DIRNAME}.so
%defattr(0644,root,root,0755)
%dir %{_datadir}/smartmet/config-schema
%{_datadir}/smartmet/config-schema/libraries.grid-files.json

%package -n %{SPECNAME}-devel
Summary: FMI Grid File library development files
Provides: %{SPECNAME}-devel
Requires: %{SPECNAME} = %{version}-%{release}
Requires: smartmet-library-newbase-devel >= 26.12.3
Requires: smartmet-library-spine-devel >= 26.12.3
Requires: smartmet-library-macgyver-devel >= 26.12.3
Requires: smartmet-library-trax-devel >= 26.12.3
Requires: %{smartmet_boost}-devel
Requires: libcurl-devel
Requires: gdal312-devel

%description -n %{SPECNAME}-devel
FMI Grid File library development files

%files -n %{SPECNAME}-devel
%defattr(0664,root,root,0775)
%{_includedir}/smartmet/%{DIRNAME}

%package -n %{SPECNAME}-test
Summary: Grid configuration and Redis content for testing the grid libraries, engine and plugins
Requires: %{SPECNAME} = %{version}-%{release}
Provides: smartmet-engine-grid-test = %{version}-%{release}
Obsoletes: smartmet-engine-grid-test < 26.10.6
Requires: smartmet-test-data >= 26.10.30

%description -n %{SPECNAME}-test
Grid configuration (grid-files, grid engine) and a Redis content database for testing the grid
libraries, the grid engine and the plugins using it

%files -n %{SPECNAME}-test
%defattr(0664,root,root,0775)
%{_datadir}/smartmet/test/grid
%attr(0755,root,root) %{_bindir}/smartmet-grid-test-config-creator
%attr(0755,root,root) %{_bindir}/smartmet-grid-test-redis

%changelog
* Wed Dec 30 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.30-1.fmi
- Fixed the transfer time interpolation: the optical flow was warped in the wrong direction and was worse than a linear blend
- Replaced the transfer time interpolation algorithm with a motion kernel which does not depend on the units of the data, handles missing values and separates motion from other change (common/OpticalFlow.h)
- transferInterpolation() takes the missing value as an argument; the helper functions of the old header are no longer exported

* Sat Dec 26 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.26-1.fmi
- The grid.crs and grid.proj4 attributes accept definitions only, not files or URLs

* Thu Dec 24 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.24-1.fmi
- Added GridDef::getRegularLatLonAxes() for the exact longitude and latitude axes of regular GRIB grids without a full coordinate array
- Concurrent cold JPEG2000 decodes of the same GRIB2 message are shared instead of being repeated

* Tue Dec 22 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.22-1.fmi
- replaceVariables replaces each $(name) of the string once and does not search the inserted values for further variables

* Mon Dec 21 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.21-1.fmi
- Identify cached grid values by their cache key and insert stamp
- Copy cached grid values with one assignment

* Thu Dec 17 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.17-1.fmi
- A projected or a rotated latlon grid defined by a latlon bounding box and a grid size or a cell size is no longer handled as a latlon grid: its bounding box, coordinates and cell size were wrong
- A latlon grid created from corners around the globe or across the antimeridian goes eastwards from its first longitude: it had no width or went westwards around the globe
- A corner of a crop area on a grid point selects the point: the first column or row of the area was dropped on GRIB1 latlon grids
- The corners (grid.llbox) of a rotated latlon or a projected grid stored from north to south follow the returned rows, as those of a latlon grid do
- Added getGridLatLonEnvelope() for the area of a grid in longitudes and latitudes: the corners of a projected or a rotated grid do not span it, and a grid may contain a pole or cross the antimeridian

* Sat Dec 12 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.12-1.fmi
- Thread safe lazy initialization of GRIB grid and data representation objects
- Atomic cache statistics counters, memory map pointer and message cache keys
- Only the first caller premaps a message

* Fri Dec 11 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.11-1.fmi
- NaN values in NetCDF float/double data and GeoTIFF float data are missing values
- Removed variable length arrays and a deprecated use of a volatile assignment result
- Fixed a memory leak when a GRIB2 message cannot be read
- Fixed GRIB1 reading of bitmap sections shorter than the section header
- Non-finite grid positions and GRIB1 values are handled as missing or outside the grid
- Fixed integer overflow in latlon grid point lookup for points far outside the grid
- Fixed integer conversions of points outside the grid and of steep line slopes

* Mon Dec 07 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.7-1.fmi
- GRIB1 simple packing: the values are packed with the reference value as it is stored in an IBM float
- Fixed the IEEE to IBM float conversion to obey the aliasing rules: an optimizing compiler could convert every value to zero

* Fri Dec 04 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.4-5.fmi
- Added a schema of the configuration settings, installed as /usr/share/smartmet/config-schema/libraries.grid-files.json

* Fri Dec 04 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.4-4.fmi
- Strings are formatted with fmt::format into std::string instead of sprintf into character buffers of fixed size
- The string splitting functions, getInt and parseUnits no longer limit the length of their input
- API/ABI change: signature_aws_s3_v4 and hash_sha256 return the hexadecimal string in a std::string
- fmt is now a build requirement

* Fri Dec 4 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.4-3.fmi
- Keep the temporary value cache of grid messages per message object

* Fri Dec 4 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.4-2.fmi
- Keep an empty last field of a CSV file that does not end with a newline
- Do not round the reference value of the simple packing encoders above the smallest value

* Fri Dec 4 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.4-1.fmi
- Fix grid point values of GRIB fields with a negative decimal scale factor
- Use the bitmap of the earlier field when the GRIB2 bitmap indicator is 254
- Fix GRIB2 latlon grids whose direction increments are not given
- Fix the Earth size of GRIB2 grids on WGS84, GRS80, IAU65 and producer defined shapes
- Apply the bitmap when decoding PNG packed GRIB2 fields
- Identify the most specific GRIB parameter definition also when a less specific one is cached
- Fix latlon grids accepting a point outside the grid in the j direction
- Fix the value modification operations of grid values
- Keep the fractions of NetCDF time values
- Keep the precision of numeric NetCDF attributes
- Accept a time zone at the end of NetCDF time units
- Keep the last field of a CSV file that does not end with a newline
- Leave out the points outside the grid from the points inside a polygon
- Fix time periods with a unit name containing the letter s
- Fix the data positions of NetCDF variables with levels
- Read NetCDF record variables
- Apply the value modification when contouring in the geometry of the data
- Fix the projection centre of GRIB2 azimuthal grids truncated to whole degrees
- Use the scale factor of the file in GRIB2 transverse Mercator grids
- Fix the row count of GRIB2 rotated and stretched Gaussian grids
- Set and return the probability properties of GRIB2 product templates
- Do not share a cached spatial reference between different GRIB2 grids
- Apply the value modification to the grid values inside a polygon
- Return original coordinates for the values inside a polygon path
- Fix GRIB1 rotated latlon grids whose direction increments are not given
- Find the grid point of latlon grids scanned from east to west
- Fix GRIB2 latlon grids scanned from east to west without direction increments
- Fix the GRIB2 simple packing encoder with a decimal scale factor
- Decode CCSDS packed GRIB2 fields whatever their sample layout flags are
- Do not leave the spatial reference of a failed GRIB2 grid in the cache
- Fix the GRIB1 simple packing encoder with a decimal scale factor
- Do not leave the spatial reference of a failed GRIB1 grid in the cache
- Do not share a cached spatial reference between different GRIB1 grids
- Read the angles of a GRIB1 Albers grid in millidegrees
- Do not leave the spatial reference of a failed geometry definition in the cache
- Read the GRIB1 row lengths of a reduced grid with vertical coordinates
- Key the coordinate list value cache by modification, coordinate order and file
- Use the WGS84 flattening for GRIB2 shape of the Earth 5
- Use scale factor 1 for KKJ transverse Mercator geometries
- Treat HTTP error statuses as read errors in the HTTP and HTTPS clients
- Do not refuse GRIB1 Albers grids whose southern pole octets are 0 0
- Never destroy the static coordinate converter and spatial reference caches
- Read the polygon values with a value modification in one batch

* Thu Dec 3 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.3-2.fmi
- Fixed binary writers and readers (write_uint64, write_int8, BitArrayWriter, MemoryWriter, BitLine), several stack buffer overflows and endless loops
- GRIB fixes: GRIB1 number included in average, world mercator, negative LoV, second order group length overflow, too short IEEE bitmaps, reduced Gaussian PROJ strings
- Grid coordinate fixes: nearest grid point between columns, latlon and rotated latlon coordinates, copied grid definitions, the land-sea mask at the North Pole and 180E
- UTC conversion without the TZ environment variable, streamline and file reading fixes

* Thu Dec 3 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.12.3-1.fmi
- Repackaged due to the ABI change of the date library in macgyver

* Mon Nov 30 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.30-1.fmi
- GDAL error messages are now included in the exceptions thrown when a GDAL call fails
- Fixed a crash in reading NetCDF files when the coordinate transformation to latlon cannot be created

* Wed Nov 25 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.25-2.fmi
- Fixed a regression in 26.11.25-1: with the memory mapper disabled, a file registered with
  a network protocol is again read from a local mount of the same path when one exists (the
  clients cluster reads WRM this way). The new error is given only when there is no local copy

* Wed Nov 25 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.25-1.fmi
- The memory mapper asks for a user mode only userfaultfd: RHEL9 refused the plain one from
  a non-root server (vm.unprivileged_userfaultfd=0), the mapper stayed disabled and all
  network grid files (for example WRM over HTTPS) were read as missing values
- Mapping a network grid file without the userfaultfd mapper now throws a clear error
  instead of "The file does not exist!"

* Sat Nov 21 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.21-1.fmi
- Isobands with NaN limits are the area of missing values: cells with missing values are no
  longer skipped when contouring
- Tests for the desliver, validate and strict contour options

* Fri Nov 20 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.20-1.fmi
- Contouring options for grid data from the contour.* attributes (getContourOptions):
  closedRange, extrapolation, strict, validate and desliver are new, and the subdivision and
  the Trax smoother are now applied to ordinary parameters too, not only to functions.
  New getIsolines/getIsobands overloads taking ContourOptions; the old ones are unchanged (ABI compatible)

* Wed Nov 18 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.18-1.fmi
- Fixed decoding of GRIB2 complex packed fields (templates 5.2 and 5.3) that have a bitmap:
  the group size validation expected a value for every grid point and rejected the message
  (for example several GFS fields)
- Fixed the string splitting functions for parts of 10000 characters
- Fixed the transfer time interpolation for grids with a dimension smaller than 16, and added a check that the grid dimensions match the number of values

* Fri Nov 13 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.13-1.fmi
- Include cleanup: headers include what they use and prefer forward declarations,
  unnecessary includes removed. No functional changes, but code using these headers may
  need to add includes it used to get indirectly

* Wed Nov 11 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.11-1.fmi
- Fixed typos in messages, comments and identifiers
- Renamed GridDefinition::insertTranformIntoCache to insertTransformIntoCache (ABI change)

* Sat Nov 7 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.7-1.fmi
- Initialize member variables that some constructors left uninitialized

* Thu Nov 5 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.11.5-1.fmi
- splitNumbers rejects numeric ranges that would expand beyond a sane element count

* Wed Oct 28 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.28-1.fmi
- The test package requires smartmet-test-data >= 26.10.30, whose grib/pal_ensemble control
  forecast has the three steps the Redis content registers

* Tue Oct 27 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.27-1.fmi
- Grid test fixture: the pal_ensemble control forecast has all steps 05-07 UTC
  (grib/pal_ensemble of smartmet-test-data 26.10.27)

* Mon Oct 26 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.26-1.fmi
- Grid test fixture: producer pal_ensemble (grib/pal_ensemble of smartmet-test-data 26.10.26), an
  ensemble control forecast and two perturbed members in one generation

* Tue Oct 20 2026 Andris Pavēnis <andris.pavenis@fmi.fi> 26.10.20-2.fmi
- Test configuration generator fix

* Tue Oct 20 2026 Andris Pavēnis <andris.pavenis@fmi.fi> 26.10.20-1.fmi
- Use UNIX socket with Valkey/Redis databse for tests

* Sun Oct 18 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.18-1.fmi
- png_load: close the file when the PNG cannot be decoded

* Sat Oct 17 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.17-1.fmi
- GRIB2 complex packing with spatial differencing: the non-missing value count read from the
  message is bounded by the number of values
- Grid test fixture: MEPS on 65 hybrid levels around Helsinki (producer meps_ml, geometry
  5910) with pressure, temperature, dewpoint, humidity and wind on each level, for soundings
- Remove the unused Int64 linearInterpolation overload
- GridDef: extract the CSV field splitting shared by the definition file loaders
- GRID::Message::getGridValueByGridPoint: index the grid modification parameters by the grid width
- linearInterpolation: fix mirrored weights in the border interpolation
- MemoryMapper: guard the mapping index, do not mark an unrelated mapping as failed
- Streamlines: never loop forever with small steps
- getFileList: identify visited directories by their real path and free it
- ConfigurationFile: add the missing separator to relative @include paths
- NetCdfFile: do not add padding bytes to byte attributes, report the right indicator
- getGridValueListByCircle: apply the value modification for lat/lon circles
- Split functions with a cognitive complexity above 25 into smaller helpers, no functional changes
- ABI change: new or changed members in installed headers, dependent packages must be rebuilt
- Isolines and isobands are computed again when no coordinate vector is given (grid
  coordinates, contour.coordinateType = GRID_COORDINATES); since 2024-10 they were always empty

* Fri Oct 16 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.16-1.fmi
- PRINT_DATA, PRINT_EVENT_LINE and PRINT_EVENT expand to expressions calling new Log members with
  printf format checking; the unused PRINT_FILE macro is removed
- Removed the unused localTimeToUtcTime and utcTimeToLocalTime
- Fixed compiler warnings and clang-tidy findings (unused code, unreachable code, empty statements, member initialization, parameter passing, noexcept), no functional changes
- ABI change: parameters passed by const reference or by value, removed unused members and defaulted copy operations, dependent packages must be rebuilt

* Thu Oct 15 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.15-1.fmi
- Declare member functions and parameters const where nothing is modified (const correctness), no functional changes
- The generated GRIB definition setters take their settings by const reference (PHP generators updated too)
- Requires 26.10.15 versions of newbase, spine due to their ABI changes
- Fixed an out-of-range read in GaussianLatitudeCache::getClosestLatitudes for the last latitude, zero-initialized the complex and second order packing value buffers, check JPEG-2000 components for null and stop log rotation if the new log file cannot be opened
- Fixed data races: GridDef read its last definition check time and the file handle cache its last cleanup time without holding the lock
- Fixed a stack overflow in png_load into a vector for images with more than one pixel, and zero-initialize the alpha channel of RGB images in png_load into a CImage
- Fixed mechanical clang-tidy findings (internal linkage, unused parameters, initialization, redundant code), no functional changes
- Fixed clang-tidy style findings (loops, nested conditionals, dead code)
- copyFile now fails on write errors instead of ignoring them
- Fixed clang-tidy correctness findings (member initialization, rule of five, printf formats, dead stores)
- PNG write errors are reported instead of terminating the process, and the PNG writer no longer leaks
- TcpClient resolves addresses with the thread safe getaddrinfo

* Sun Oct 11 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.11-1.fmi
- Failed file writes, closes and seeks are now reported instead of being ignored
- Generated GRIB definition classes: override, defaulted copy/move, no sprintf into a fixed buffer for attribute names
- The definition class generators run on PHP 8 and read the definitions from the given directory
- Use auto and return {} where clang-tidy suggests it, no functional changes
- Mark overriding methods override and use nullptr, no functional changes
- Use = default and using declarations where clang-tidy suggests it, no functional changes
- Remove redundant void parameter lists and use bool literals, no functional changes
- Use emplace and C++ standard library headers where clang-tidy suggests it, no functional changes
- Use raw string literals and std::make_shared where clang-tidy suggests it, no functional changes
- Use range-based for loops where clang-tidy suggests it, no functional changes
- Parenthesize macro arguments where clang-tidy suggests it

* Thu Oct  8 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.8-2.fmi
- GRIB2 Lambert azimuthal equal area grids report their metric cell size in kilometres
  like the other projections, not in metres (BRAINSTORM-3518)

* Tue Oct  6 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.6-1.fmi
- New smartmet-library-grid-files-test package with the grid test configuration and
  smartmet-grid-test-config-creator, moved here from smartmet-engine-grid-test so that
  grid-content tests no longer depend on the grid engine

* Sat Oct 03 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.3-2.fmi
- QueryData geometries are identified with the exact grid step (rounded only to the precision
  of the geometry configuration). The step used to be truncated to whole metres in metric
  projections and divided by the number of columns instead of intervals in latlon projections,
  so the coordinates drifted from those of the data (up to a grid cell at the far edge)
- Configuration lines made by older versions still match; the reader then prints the exact
  replacement line once per geometry, as it does when the configured earth radius differs
  from that of the data
- The suggested line for a missing QueryData geometry includes the earth axes of the data

* Sat Oct 03 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.3-1.fmi
- Mercator grids no longer return inf coordinates (wrong latitude of origin)
- Rotated latlon grid point searches no longer round coordinates to 0.01 degrees, which moved
  the result by up to half a grid cell on fine grids
- Fixed increments derived from the first and last grid points (n vs n-1, GRIB1 units) and made
  GRIB1 rotated latlon coordinates and grid point searches use the same increments
- GRIB1 latlon increments are refined from the first and last grid points, removing a drift of
  up to a grid cell caused by the millidegree rounding of the coded increments
- Points on the first row or column are no longer reported outside the grid due to round-off
- GRIB2 files with reduced grids (optional list of numbers of points) can be read
- GRIB1 second order packing written by ecCodes is decoded
- GRIB1 Gaussian grids return coordinates by grid point
- Nearest time interpolation of point values no longer always chooses the earlier time
- Bounded GRIB2 repeated field and point list lengths by the data (found by fuzzing)
- GeoTIFF metadata is read into a heap buffer instead of a stack array sized by the file
- Tests use Boost.Test, run in CI and fail when their fixtures are missing; new tests decode
  synthetic GRIB1/GRIB2 files of all common grid types and packings against ecCodes, and
  round-trip coordinates for every configured geometry

* Fri Oct 02 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.10.2-1.fmi
- Use Fmi::Cache::Cache again instead of Fmi::Cache::ClockCache, which was removed from macgyver
  26.10.2 since Fmi::Cache::Cache now uses the same CLOCK eviction. CLOCK is faster than LRU since
  a cache hit only takes a shared lock
- Removed GridCache.h and the GRID_FILES_LRU_CACHE build option

* Sat Sep 26 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.9.26-2.fmi
- Security: hardened GRIB decoders against crafted messages (heap overflow / OOB reads).
  Enforce that GRIB2 complex-packing group sizes sum to the declared value count, bound
  GRIB2 bitmap reads by the bitmap length, bound JPEG-2000 sample reads by the image size,
  bound the PNG read callback by the input buffer, replace GRIB1 second-order stack VLAs
  with heap vectors and validate the group/differencing descriptors, and guard nx*ny
  overflow in the value count.

* Sat Sep 26 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.9.26-1.fmi
- Use Fmi::Cache::ClockCache for the internal caches: find() no longer takes an exclusive lock,
  which removes lock contention on repeated point transformations (3.2x faster point queries
  with 16 threads). Build with -DGRID_FILES_LRU_CACHE to use the LRU Fmi::Cache::Cache instead
- Requires macgyver 26.9.26 for ClockCache

* Fri Sep 25 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.9.25-1.fmi
- Fixed misspelt attribute keys set by MessageProcessing (contour.interpolationt.type,
  grid.ogiginal.relativeUV)
- Removed a redundant madvise(MADV_DONTDUMP) call; Fmi::MappedFile already applies it

* Wed Sep 23 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.9.23-1.fmi
- Repackaged since moving from boost::shared_lock to std::shared_lock

* Wed Sep 23 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.9.23-1.fmi
- Faster area queries (getGridValueListByCircle/Polygon): grid point coordinates are now transformed in one batch instead of one point at a time, avoiding per-point cache lookups, locks and PROJ calls
- Latlon circle queries cache the grid points inside the circle per geometry, so all times, levels and parameters of the same model share them
- New virtual method getGridLatLonCoordinatesByGridPointList (ABI change)
- Fixed getGridValuesByPointList returning extra or missing values for out-of-grid points
- Fixed a data race in CoordinateConverter transformation slot selection

* Wed Sep 16 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.9.16-1.fmi
- Repackaged due to Fmi::Cache::Cache locking changes
- Fixed the build and devel dependencies to require smartmet-library-macgyver-devel

* Thu Aug 27 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.8.27-1.fmi
- Flip returned grid coordinates when the data is flipped

* Tue Jul 14 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> 26.7.14-1.fmi
- GRIB2: batch getGridValueVectorByLatLonCoordinateList so a coordinate list is
  resolved with a single decompression-cache access instead of one locked
  ValueCache::getValue() per grid point; results are identical to the per-point path
- ValueCache: fix data race on the hit/miss counters and the LRU access clock, which
  were updated with non-atomic increments while holding only the shared read lock;
  they are now relaxed std::atomic counters

* Fri Jul 10 2026 Andris Pavēnis <andris.pavenis@fmi.fi> 26.7.10-1.fmi
- 2 bugs fixed by Anthropic Fable 5
  IndexCache::addIndexVector: three of four insert branches bypass the 500-entry limit check
  GaussianLatitudeCache::getLatitudes has a while loop that never increments its counter — a latent hang

* Tue Jun 30 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> 26.6.30-1.fmi
- Fix vertically flipped download output for north-to-south stored grids on the full-grid geometry
  fast-path: the direct-copy path reverses the data rows to south-to-north but the grid.llbox/grid.bbox
  latitudes (taken from storage corners) were left in north-to-south order, so the encoder produced a
  north-to-south header over south-to-north data. Swap the box latitudes to match the reordered data,
  keeping the getLongitude longitude normalization intact

* Fri Jun 26 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> 26.6.26-1.fmi
- Thread naming: Named the memory-mapper fault handler and processing threads

* Wed Jun 24 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.6.24-5.fmi
- Fix grid.llbox regression for the full-grid geometry fast-path: set the bounding box from the
  first/last storage points normalized with getLongitude, matching getGridLatLonCoordinatesByGeometry,
  so global wrap-around grids no longer collapse to a 0.1-degree band downstream
* Wed Jun 24 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.6.24-4.fmi
- Normalize the scan order when fetching the original grid by direct copy, so data
  stored north to south is no longer flipped (enables fast native data fetching)
- Normalize the global latlon bounding box longitudes and cell size in the direct copy
  so global grids encode correctly
* Wed Jun 24 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.6.24-3.fmi
- Assume WGS84 for GRIB2 earth shape 7 (producer-specified axes), since model runners
  commonly store the model sphere there instead of WGS84 and the data aligns with WGS84 maps
* Wed Jun 24 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.6.24-2.fmi
- Keep spatial references alive while their coordinate converter is cached to prevent
  reuse of freed CRS addresses returning a converter built for the wrong projection
* Wed Jun 24 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.6.24-1.fmi
- Added a contour.threads request attribute to parallelize contouring over row-bands
* Mon Jun 15 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.6.15-1.fmi
- Improved multipoint fetching
* Fri Jun 12 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.6.12-1.fmi
- Accept grid points falling a tiny fraction of a grid cell outside the grid border
  due to floating point inaccuracy in coordinate transformations by clamping them
  onto the border; fixes missing values at grid borders on native and resampled grids
* Tue May 26 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.5.26-2.fmi
- Fixes to handling coordinates
* Tue May 26 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.5.26-1.fmi
- Fixed NetCDF dimension/variable name parsing to strip 4-byte alignment padding
* Wed May 20 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.5.20-1.fmi
- Security improvements
- Fixed handling of global data longitudes
* Wed Apr 22 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.4.22-1.fmi
- Added option for subdividing contouring cells by bilinear interpolation
* Fri Apr 17 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.4.17-1.fmi
- Added limited GeoTiff support
* Mon Apr 13 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> 26.4.13-1.fmi
- Repackaged due to API changes
* Wed Mar 18 2026 Andris Pavēnis <andris.pavenis@fmi.fi> 26.3.18-2.fmi
- Fix RockyLinux 9 and 10 build (missing include)
* Wed Mar 18 2026 Mika Heiskanen <mika.heiskanen@fmi.fi> - 26.3.18-1.fmi
- Enable multiple data sources
* Wed Feb  4 2026 Andris Pavēnis <andris.pavenis@fmi.fi> 26.2.4-1.fmi
- Update to proj-9.7, gdal-3.12, fmt-12
* Mon Dec 29 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> 25.12.29-1.fmi
- New interpolation methods
- New image processing functions
- Improved coordinate caching
- Added error margins to grid border tests to avoid unnecessary errors
* Thu Nov 27 2025 Andris Pavēnis <andris.pavenis@fmi.fi> 25.11.27-2.fmi
- Added support of topography information
* Wed Oct 15 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.10.15-1.fmi
- Improved memory mapping error messages
- Added new product template implementations for aerosol data
* Mon Oct  6 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> 25.10.6-1.fmi
- Improved memory mapping calls
- Improved image support
* Mon Aug 25 2025 Andris Pavēnis <andris.pavenis@fmi.fi> 25.8.25-1.fmi
- Added support for Transverse Mercator projektion (grib2 only)
* Thu Jul 24 2025 Andris Pavēnis <andris.pavenis@fmi.fi> 25.7.24-1.fmi
- Fix coordinate transformation implementation for use in cache
* Fri May 30 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.5.30-1.fmi
- Minor improvements to str->number error reporting
* Thu May 22 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.5.22-1.fmi
- Repackaged to hide dark() implementation details
* Wed May 21 2025 Andris Pavēnis <andris.pavenis@fmi.fi> 25.5.21-1.fmi
- Avoid possibility of infinite loop in SmartMet::tuneLevels()
* Tue Apr  8 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.4.8-1.fmi
- Added support for geometry groups so that for example data resolution can change in time
* Wed Mar 19 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.3.19-1.fmi
- Added possibility to request state information
* Tue Feb 18 2025 Andris Pavēnis <andris.pavenis@fmi.fi> 25.2.18-1.fmi
- Update to gdal-3.10, geos-3.13 and proj-9.5
* Thu Jan 30 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.1.30-1.fmi
- Fixed time and level interpolation used with lower resolution contours
* Thu Jan  9 2025 Mika Heiskanen <mika.heiskanen@fmi.fi> - 25.1.9-1.fmi
- Added definitions for aggregations and processing types
- Added context info extensions for parameter details
* Fri Dec 13 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.12.13-1.fmi
- Using requested grid size if the requested grid is bigger than the original grid
* Thu Nov 28 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.11.28-1.fmi
- Separating data and contour interpolation
* Thu Oct 31 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.10.31-1.fmi
- Improved size checks
* Mon Oct 28 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.10.28-1.fmi
- Fixed problem in returning data coordinates
* Sat Oct 26 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.10.26-1.fmi
- Safer array comparisons
* Wed Oct 23 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.10.23-1.fmi
- Enable data resolution based grid sizes for contours
* Wed Oct 16 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.10.16-1.fmi
- Added a possiblity to use locally cached files
- Use openjpeg2 instead of jasper
- Removed incorrect sanity check for the grid data size
- Added a file copy function that notices when the shutdown request is active
- Avoid possible undefined pointer dereference
* Tue Sep  3 2024 Andris Pavēnis <andris.pavenis@fmi.fi> 24.9.3-1.fmi
- Improved logic related to NetCDF parameter processing
- Accepting partial page data if it comes from the end of the file
- Code cleanup
* Wed Aug  7 2024 Andris Pavēnis <andris.pavenis@fmi.fi> 24.8.7-1.fmi
- Update to gdal-3.8, geos-3.12, proj-94 and fmt-11
* Fri Jul 12 2024 Andris Pavēnis <andris.pavenis@fmi.fi> 24.7.12-1.fmi
- Replace many boost library types with C++ standard library ones
* Thu Jun 13 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.6.13-2.fmi
- Improvements to memory mapping local and external files
* Thu Jun 13 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.6.13-1.fmi
- Added more information to error messages on AEC decoding failures
* Wed Jun 12 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.6.12-1.fmi
- Added thread protection for libaec decompression functions
* Tue Jun 11 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.6.11-1.fmi
- Improved loading of S3 files
* Fri Jun  7 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.6.7-1.fmi
- Use MemoryReader at all necessary places
* Thu Jun  6 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.6.6-1.fmi
- MemoryMapper thread safety improvements
* Thu May 30 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.5.30-1.fmi
- Added unit information into level types
* Wed May 29 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.5.29-1.fmi
- Repackaged due to Fmi::DateTime changes
* Wed May 22 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.5.22-1.fmi
- Improved S3 file size checks
* Mon May 20 2024 Andris Pavēnis <andris.pavenis@fmi.fi> 24.5.20-1.fmi
- Changed level value calculations to support the use of the  scale factor
* Wed May 15 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.5.15-2.fmi
- Disabled a check which does not work for the startup cache
* Wed May 15 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.5.15-1.fmi
- Improved S3 file size detection
* Fri May 10 2024 Andris Pavēnis <andris.pavenis@fmi.fi> 24.5.10-1.fmi
- Changed spatial references to use shared pointers
* Mon May  6 2024 Andris Pavēnis <andris.pavenis@fmi.fi> 24.5.6-1.fmi
- Use Date library (https://github.com/HowardHinnant/date) instead of boost date_time
* Fri May  3 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.5.3-1.fmi
- Improved caching
- Added level type information that defines relationship of level values (linear, logarithmic, just a number)
* Tue Mar 26 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.3.26-1.fmi
- Fixed localTimeToUtcTime to work for spring time DST changes
* Fri Mar 22 2024 Andris Pavēnis <andris.pavenis@fmi.fi> 24.3.22-1.fmi
- Add method to common/GeneralFunctions
* Wed Mar 20 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.3.20-1.fmi
- Added safety checks against accessing empty arrays
* Sat Mar 16 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.3.16-1.fmi
- Fixed cache statistics reset
* Fri Feb 23 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> 24.2.23-1.fmi
- Full repackaging
* Thu Feb 22 2024 Mika Heiskanen <mheiskan@rhel8.dev.fmi.fi> - 24.2.22-1.fmi
- Fixed RotatedLatLon scanning mode settings
* Tue Feb 20 2024 Mika Heiskanen <mheiskan@rhel8.dev.fmi.fi> - 24.2.20-1.fmi
- Enabled caching grids to disk
* Tue Feb  6 2024 Mika Heiskanen <mheiskan@rhel8.dev.fmi.fi> - 24.2.6-1.fmi
- Print more information on Boost MappedFile failures
* Mon Feb  5 2024 Mika Heiskanen <mheiskan@rhel8.dev.fmi.fi> - 24.2.5-1.fmi
- Concurrency improvements for loading remove files
- Improvements to writing GRIB files
* Tue Jan 30 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> 24.1.30-1.fmi
- Repackaged due to newbase ABI changes
* Thu Jan  4 2024 Mika Heiskanen <mika.heiskanen@fmi.fi> - 24.1.4-1.fmi
- Minor updates needed for writing GRIB files
- Removed unnecessary PROT_WRITE flag when using mmap()
* Fri Dec 22 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.12.22-1.fmi
- Added double lock detection
- Added errno information to mmap failures
* Mon Dec 18 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.12.18-1.fmi
- Fixed potential deadlock
- Enabled writing GRIB files
* Tue Dec 12 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.12.12-1.fmi
- Reset memory pointer after failed memory mapping attempt
* Thu Dec  7 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.12.7-1.fmi
- Updated exception information for memory mapping
* Tue Dec  5 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.12.5-1.fmi
- Fixed too large array allocation to use dynamic memory allocation
* Mon Dec  4 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.12.4-1.fmi
- Bug fix to bilinear interpolation when one grid cell value is missing
* Tue Nov 28 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.11.28-1.fmi
- Automatically disable own memory mapper code for kernels prior version 4
* Thu Nov 23 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.11.23-1.fmi
- Name of the memory mapped file added to the exception object
* Tue Nov 21 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.11.21-1.fmi
- Repackaged since MappedFile ABI changed
* Fri Nov 17 2023 Pertti Kinnia <pertti.kinnia@fmi.fi> - 23.11.17-1.fmi
- Added cooordinate cache and fixed emplace_back methods
* Thu Nov 16 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.11.16-1.fmi
- Improved grid point discovery when the area center and the radius is given
* Tue Nov 14 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.11.14-1.fmi
- Grid center and metric box definition enabled for all projections
* Mon Nov 13 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.11.13-1.fmi
- Fixed bbox coordinate calculations for metric grid with latlon center point
* Mon Nov  6 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.11.6-1.fmi
- Fixed grid size calculations
* Thu Nov  2 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.11.2-1.fmi
- Fixed coordinate conversion prosessing
* Mon Oct 30 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.10.30-1.fmi
- Fixed handling of rotated latlon projection
* Fri Oct 20 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.10.20-1.fmi
- Fixed a bug in ccsds packing
* Thu Oct 12 2023 Andris Pavēnis <andris.pavenis@fmi.fi> 23.10.12-1.fmi
- Fixed geometry addition notice
* Tue Oct  3 2023 Andris Pavēnis <andris.pavenis@fmi.fi> 23.10.3-1.fmi
- Repackage to require newer libwebp13 (CVE-2023-4863)
* Fri Sep 29 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.9.29-1.fmi
- Handle UserFault failures more gracefully, just disable our own memory mapping code
* Mon Sep 11 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.9.11-1.fmi
- Adding grid size coordinate cache statistics information
- Added cache for grid size coordinate conversions.
- Returning grid metric size in kilometers
* Mon Aug 21 2023 Andris Pavēnis <andris.pavenis@fmi.fi> 23.8.21-1.fmi
- Use Fmi::MappedFile
* Fri Aug  4 2023 Andris Pavēnis <andris.pavenis@fmi.fi> 23.8.4-1.fmi
- Fix memory leaks
* Fri Jul 28 2023 Andris Pavēnis <andris.pavenis@fmi.fi> 23.7.28-1.fmi
- Repackage due to bulk ABI changes in macgyver/newbase/spine
* Mon Jul 24 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.7.24-1.fmi
- Trax API now uses float for data values
* Mon Jul 10 2023 Andris Pavēnis <andris.pavenis@fmi.fi> 23.7.10-1.fmi
- Use postgresql 15, gdal 3.5, geos 3.11 and proj-9.0
* Tue Jun  6 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.6.6-1.fmi
- Minor fix to image rendering
* Thu Mar  9 2023 Mika Heiskanen <mheiskan@rhel8.dev.fmi.fi> - 23.3.9-1.fmi
- Use enums instead of static ints to make ASAN builds work
* Thu Feb 23 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.2.23-1.fmi
- Adding possibility to use default value when replacing variables
* Mon Feb 20 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.2.20-1.fmi
- Added streamline processing
* Tue Jan 24 2023 Andris Pavēnis <andris.pavenis@fmi.fi> 23.1.24-1.fmi
- Add missing RPM requires
* Mon Jan 23 2023 Andris Pavēnis <andris.pavenis@fmi.fi> 23.1.23-1.fmi
- Repackage due to new version of libwebp (1.3.0)
* Thu Jan 19 2023 Mika Heiskanen <mika.heiskanen@fmi.fi> - 23.1.19-1.fmi
- Added streamline counting functions and some image functions
* Thu Dec 22 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.12.22-1.fmi
- Thread safety fixes
- Fixed new/delete combinations for some arrays
* Mon Dec 19 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.12.19-1.fmi
- Repackaged since Trax ABI changed due to addition of Grid::shell()
* Mon Dec 12 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.12.12-1.fmi
- Value of the requested configuration parameter not changed if the parameter is not found
- Added filesys support for the grid cache
- Improved memory mapping
- Added AWS4-HMAC-SHA256 authentication support for the memory mapper
* Tue Nov  8 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.11.8-1.fmi
- More improvements to userfaultd based memory mapper
* Thu Oct 20 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.10.20-1.fmi
- Improved userfaultd mechanisms
* Tue Oct 11 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.10.11-1.fmi
- Delay userfaultfd initialization until needed since it is blocked in Docker containers
* Mon Oct 10 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.10.10-1.fmi
- Implemented user fault based memory mapping
* Thu Sep 29 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.9.29-1.fmi
- Repackaged with changed Trax API
* Wed Sep 21 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.9.21-1.fmi
- Fixed bug in isoline generation
* Tue Aug 23 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.6.23-1.fmi
- Added cache statistics
* Fri Jun 17 2022 Andris Pavēnis <andris.pavenis@fmi.fi> 22.6.17-1.fmi
- Add support for RHEL9. Update libpqxx to 7.7.0 (rhel8+) and fmt to 8.1.1
* Tue May 24 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.5.24-1.fmi
- Repackaged due to NFmiArea ABI changes
* Fri May 20 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.5.20-1.fmi
- Repackaged due to ABI changes to newbase LatLon methods
* Thu May 19 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.5.19-1.fmi
- Removed redundant newbase projection includes to avoid deprecated dependencies
* Mon May 16 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.5.16-1.fmi
- Use Trax instead of Tron for contouring
* Tue Mar 15 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.3.15-1.fmi
- Fixes to ModificationLock
* Tue Mar  8 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.3.8-1.fmi
- Using Fmi::ValueFormatter instead of Spine::ValueFormatter
* Mon Mar  7 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.3.7-1.fmi
- Fixed possible deadlock situation
* Mon Feb 28 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.2.28-1.fmi
- Performance improvements
* Wed Feb  9 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.2.9-1.fmi
- Improved attribute parsing
* Tue Jan 25 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.1.25-1.fmi
- Increased use of shared_ptr for memory management
* Fri Jan 21 2022 Andris Pavēnis <andris.pavenis@fmi.fi> 22.1.21-1.fmi
- Repackage due to upgrade of packages from PGDG repo: gdal-3.4, geos-3.10, proj-8.2
* Thu Jan 13 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.1.13-1.fmi
- Improved time interpolation
* Wed Jan  5 2022 Mika Heiskanen <mika.heiskanen@fmi.fi> - 22.1.5-1.fmi
- Added small utility functions
* Tue Dec  7 2021 Andris Pavēnis <andris.pavenis@fmi.fi> 21.12.7-1.fmi
- Update to postgresql 13 and gdal 3.3
* Mon Nov 15 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.11.15-1.fmi
- New CSV utility functions
* Thu Nov 11 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.11.11-1.fmi
- Repackaged since ValueFormatter ABI changed
* Fri Oct 29 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.10.29-1.fmi
- Added support for querydata
* Tue Oct 19 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.10.19-1.fmi
- Added low level filtering capability
* Mon Oct 11 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.10.11-1.fmi
- Simplified GRIB metadata structures
* Mon Oct  4 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.10.4-1.fmi
- Improved GRIB identification
- Simplified configuration files
* Wed Sep 15 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.9.15-1.fmi
- NetCDF support
* Tue Aug 31 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.8.31-1.fmi
- Repackaged due to Spine changes
* Tue Jun  8 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.6.8-1.fmi
- Reduced memory use of data archive browsers
* Tue Jun  1 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.6.1-1.fmi
- Reduced memory usage
* Tue May 25 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.5.25-1.fmi
- Enable overriding incorrect earth radius settings in GRIB files
* Tue Apr 13 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.4.13-1.fmi
- Converting negative longitude values when unsigned longitudes are required
* Fri Apr  9 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.4.9-1.fmi
- Faster contouring with the latest Tron library
- Allow grid point calculations outside the grid
- Fixed linear interpolation in the border areas
- Fixed grid handling when a GRIB bitmask is set
* Wed Mar 31 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.3.31-1.fmi
- Enable cropping over grid borders when the grid is global 
* Mon Mar 29 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.3.29-2.fmi
- Fixed grid size calculations to use correct units
* Mon Mar 29 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.3.29-1.fmi
- Fixed to landscaping
- Allow larger grid downloads (10000x10000)
- Fixes to array limit checks
* Tue Mar 23 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.3.23-1.fmi
- Fixed grid size calculations
- Added checks against uninitialized shared pointers
- Updated parameter and geometry definitions
* Thu Mar  4 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.3.4-1.fmi
- Avoid copying MessageInfo into message search structures if the message is already there
* Thu Feb 25 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.2.25-1.fmi
- Added lon_wrap support for data using 0...360 longitudes
* Wed Feb 24 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.2.24-1.fmi
- Fixed a rounding issue in coordinate comparisons
- Fixed linear interpolation to handle special cases where a coordinate is exactly on a vertex
* Mon Feb 15 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.2.15-1.fmi
- Ported to use the new Tron contouring API
* Wed Feb  3 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.2.3-1.fmi
- Prefer time_t over std::string for speed
* Wed Jan 27 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.1.27-1.fmi
- Performance improvements
* Thu Jan 21 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.1.21-1.fmi
- Improved thread safety
* Tue Jan 19 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.1.19-1.fmi
- Performance improvements
* Thu Jan 14 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.1.14-1.fmi
- Repackaged smartmet to resolve debuginfo issues
* Tue Jan 12 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.1.12-1.fmi
- Fixed rotated latlon projection code to work with GDAL 3.2
* Mon Jan 11 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.1.11-1.fmi
- Fixed projection code to work with GDAL 3.2
* Tue Jan  5 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.1.5-1.fmi
- Upgrade to GEOS 3.9
* Mon Jan  4 2021 Mika Heiskanen <mika.heiskanen@fmi.fi> - 21.1.4-1.fmi
- Fixed deprecated copy constructor implementations
* Wed Dec 30 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.12.30-1.fmi
- Removed openjpeg dependency
* Mon Dec 28 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.12.28-1.fmi
- Performance improvements
- Fixed a grid dimension bug
* Thu Dec  3 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.12.3-1.fmi
- Added polygon path length calculation
- Optimized getting grid values by grid point
* Tue Nov 24 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.11.24-2.fmi
- Faster utcTimeFromTimeT
* Tue Nov 24 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.11.24-1.fmi
- Improved error messages
- Performance improvements
* Thu Oct 22 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.10.22-1.fmi
- Performance improvements
* Thu Oct 15 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.10.15-1.fmi
- Use Fmi::Exception
- Checking message position and size against the file size before message creation
- Minor improvements
* Thu Oct  1 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.10.1-1.fmi
- Checking message position and size against the file size before message creation
* Wed Sep 23 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.23-1.fmi
- Use Fmi::Exception instead of Spine::Exception
* Fri Sep 18 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.18-1.fmi
- Performance improvements
- delete[] fix
* Tue Sep 15 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.15-1.fmi
- ModificationLocks can now be disabled if the modifications are known to be safe
* Mon Sep 14 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.14-1.fmi
- Added LAEA projection support
* Tue Sep  8 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.8-2.fmi
- Fixed LCC coordinate calculation bug
* Tue Sep  8 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.8-1.fmi
- Fixed hash problem with the coordinate transform cache
* Mon Sep  7 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.9.7-1.fmi
- Updated grid coordinate processing and caching
* Mon Aug 31 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.31-1.fmi
- Speed improvements
* Fri Aug 21 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.21-2.fmi
- Use Fmi::to_string instead of std::to_string for speed
* Fri Aug 21 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.21-1.fmi
- Upgrade to fmt 6.2
* Thu Aug 20 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.20-1.fmi
- Bug fix to filesys2smartmet functions
* Wed Aug 19 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.19-2.fmi
- Fixed GRIB1 reference time calculation
* Wed Aug 19 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.19-1.fmi
- Fixed speed optimized version of time interpolation
* Tue Aug 18 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.18-1.fmi
- More speed improvements
* Fri Aug 14 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.14-1.fmi
- Further speed improvements
* Tue Aug 11 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.11-1.fmi
- Speed improvements
* Mon Aug 10 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.8.10-1.fmi
- Avoid POSIX localtime functions requiring thread safe access to TZ
* Mon Jun 15 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.6.15-1.fmi
- Fixed virtual file id initialization
* Mon Jun  8 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.6.8-1.fmi
- Added new radon configuration files
- Improved memory mapping safety
* Fri May 15 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.5.15-1.fmi
- Code generated from eccodes templates instead of grib_api ones
- Added forecast type metadata
* Thu Apr 30 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.4.30-1.fmi
- Improved error messages
- Improved parameter and producer handling
* Sat Apr 18 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.4.18-1.fmi
- Upgrade to Boost 1.69
* Fri Apr  3 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.4.3-1.fmi
- Improved time string handling
- Added a generic Message class for handling grids
* Tue Mar 10 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.3.10-1.fmi
- Expanded perturbation number detection functionality
* Thu Mar  5 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.3.5-1.fmi
- Integrated GRIB1 and GRIB2 handling to be able to support both versions in a single file
* Tue Feb 25 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.2.25-1.fmi
- Updated request counting functionality
* Thu Feb 20 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.2.20-1.fmi
- Fixed Info-view of grid-gui
* Wed Feb 19 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.2.19-1.fmi
- Fixed coordinate counting
- Enabled native message fetching
- Added thread protection for message reading
- Refactored code
* Wed Jan 29 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.1.29-1.fmi
- Improved bbox handling
- Improved parameter handling
* Thu Jan 16 2020 Mika Heiskanen <mika.heiskanen@fmi.fi> - 20.1.16-1.fmi
- Fixes to forecast time calculations
- Added grid.llbox response
* Wed Dec 11 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.12.11-1.fmi
- Improvements to low level utility functions
* Thu Dec  5 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.12.5-1.fmi
- Fixed GRIB earth radius reader to use provided radius instead of major axis
* Wed Dec  4 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.12.4-1.fmi
- Added new response attributes
- Ensure all timesteps use the same bounding box
- Enable outer border definition for llbox
- Fixed crop area coordinates
* Fri Nov 22 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.11.22-1.fmi
- Added cropping support
- Geometry parameter fixes
* Wed Nov 20 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.11.20-1.fmi
- Rebuilt due to newbase and spine ABI changes
* Thu Nov  7 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.11.7-1.fmi
- Improved decimal precisions
* Thu Oct 31 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.10.31-1.fmi
- Fixed message counter
* Fri Oct 25 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.10.25-1.fmi
- Some minor fixes
* Tue Oct  1 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.10.1-2.fmi
- Improved rotated latlon spatial reference
* Tue Oct  1 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.10.1-1.fmi
- Fixed rotated latlon calculations
* Fri Sep 20 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.9.20-1.fmi
- Optimized SmartMet::toTimeT for speed (avoid using tzset)
* Thu Sep 19 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.9.19-1.fmi
- Fixed rotated latlon spatial reference
- Fixed potential eternal loop
* Fri Aug  9 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.8.9-1.fmi
- Numerous improvements
* Tue May 14 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.5.14-1.fmi
- Parameter mapping updated
- Bug fix to point data cache
* Fri May 10 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.5.10-1.fmi
- New attribute search methods
* Mon May  6 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.5.6-1.fmi
- Added possibility to download GRIB1/GRIB2 files
* Tue Apr  2 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.4.2-1.fmi
- Fix to Mercator projection
- Fix to a thread safety problem
* Wed Mar 20 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.3.20-1.fmi
- Fixed memory leak
* Tue Mar 19 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.3.19-1.fmi
- Fixed deadlock
* Fri Mar 15 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.3.15-1.fmi
- Various improvements
* Fri Feb 15 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.2.15-1.fmi
- Various improvements
* Thu Jan 17 2019 Mika Heiskanen <mika.heiskanen@fmi.fi> - 19.1.17-1.fmi
- Various improvements
* Tue Oct 23 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.10.23-1.fmi
- Various improvements
* Mon Oct 15 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.10.15-1.fmi
- Implemented CCSDS packing
* Mon Oct  1 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.10.1-1.fmi
- New release
* Wed Sep 26 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.9.26-1.fmi
- New release
* Mon Sep 10 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.9.10-1.fmi
- New release
* Thu Aug 30 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.8.30-1.fmi
- Silenced CodeChecker warnings
* Tue Aug 28 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.8.28-1.fmi
- Package latest version
* Mon Aug 27 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.8.27-1.fmi
- Package latest version
* Thu Jun 14 2018 Roope Tervo <roope.tervo@fmi.fi> - 18.6.14-1.fmi
- Build for testing
* Thu Jan 25 2018 Mika Heiskanen <mika.heiskanen@fmi.fi> - 18.1.25-1.fmi
- First packaged version
