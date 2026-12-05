# OpenAL Soft and libarchive.  Linux uses the system's.  macOS builds both from
# their pinned source releases as static libraries, for every architecture of
# CMAKE_OSX_ARCHITECTURES and its deployment target, so the app needs nothing
# from Homebrew to run.

if (NOT APPLE)
  find_package(OpenAL REQUIRED)
  find_package(LibArchive REQUIRED)
  # FindOpenAL's directory is the one with al.h; <AL/al.h> needs the one above.
  get_filename_component(M59_OPENAL_INCLUDE "${OPENAL_INCLUDE_DIR}" DIRECTORY)
  return()
endif()

include(ExternalProject)
set(deps "${PROJECT_BINARY_DIR}/deps")
file(MAKE_DIRECTORY "${deps}/include")
string(REPLACE ";" "$<SEMICOLON>" archs "${CMAKE_OSX_ARCHITECTURES}")
set(common_args
  -DCMAKE_BUILD_TYPE=Release
  -DCMAKE_INSTALL_PREFIX=${deps}
  -DCMAKE_INSTALL_LIBDIR=lib
  -DCMAKE_OSX_ARCHITECTURES=${archs}
  -DCMAKE_OSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}
  -DCMAKE_POSITION_INDEPENDENT_CODE=ON
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5)

ExternalProject_Add(m59_openal_soft
  URL https://openal-soft.org/openal-releases/openal-soft-1.24.3.tar.bz2
  URL_HASH SHA256=cb5e6197a1c0da0edcf2a81024953cc8fa8545c3b9474e48c852af709d587892
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  CMAKE_ARGS ${common_args} -DLIBTYPE=STATIC -DALSOFT_UTILS=OFF -DALSOFT_EXAMPLES=OFF -DALSOFT_TESTS=OFF
    -DALSOFT_INSTALL_CONFIG=OFF -DALSOFT_INSTALL_HRTF_DATA=OFF -DALSOFT_INSTALL_AMBDEC_PRESETS=OFF
  BUILD_BYPRODUCTS "${deps}/lib/libopenal.a")

ExternalProject_Add(m59_libarchive
  URL https://github.com/libarchive/libarchive/releases/download/v3.8.1/libarchive-3.8.1.tar.xz
  URL_HASH SHA256=19f917d42d530f98815ac824d90c7eaf648e9d9a50e4f309c812457ffa5496b5
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  # Only what the client's update packages need: zip and its deflate (the
  # system's zlib).
  CMAKE_ARGS ${common_args} -DBUILD_SHARED_LIBS=OFF -DENABLE_TEST=OFF -DENABLE_TAR=OFF -DENABLE_CPIO=OFF
    -DENABLE_CAT=OFF -DENABLE_UNZIP=OFF -DENABLE_OPENSSL=OFF -DENABLE_MBEDTLS=OFF -DENABLE_NETTLE=OFF
    -DENABLE_LIBB2=OFF -DENABLE_LZ4=OFF -DENABLE_LZO=OFF -DENABLE_LZMA=OFF -DENABLE_ZSTD=OFF -DENABLE_BZip2=OFF
    -DENABLE_LIBXML2=OFF -DENABLE_EXPAT=OFF -DENABLE_PCREPOSIX=OFF -DENABLE_PCRE2POSIX=OFF -DENABLE_ICONV=OFF
    -DENABLE_ACL=OFF -DENABLE_XATTR=OFF -DENABLE_WERROR=OFF
  BUILD_BYPRODUCTS "${deps}/lib/libarchive.a")

add_library(OpenAL::OpenAL STATIC IMPORTED GLOBAL)
set_target_properties(OpenAL::OpenAL PROPERTIES IMPORTED_LOCATION "${deps}/lib/libopenal.a"
  INTERFACE_INCLUDE_DIRECTORIES "${deps}/include/AL" INTERFACE_COMPILE_DEFINITIONS AL_LIBTYPE_STATIC
  INTERFACE_LINK_LIBRARIES "-framework CoreAudio;-framework AudioToolbox;-framework CoreFoundation")
add_dependencies(OpenAL::OpenAL m59_openal_soft)
file(MAKE_DIRECTORY "${deps}/include/AL")
set(M59_OPENAL_INCLUDE "${deps}/include")

add_library(LibArchive::LibArchive STATIC IMPORTED GLOBAL)
set_target_properties(LibArchive::LibArchive PROPERTIES IMPORTED_LOCATION "${deps}/lib/libarchive.a"
  INTERFACE_INCLUDE_DIRECTORIES "${deps}/include" INTERFACE_COMPILE_DEFINITIONS LIBARCHIVE_STATIC
  INTERFACE_LINK_LIBRARIES "z")
add_dependencies(LibArchive::LibArchive m59_libarchive)
