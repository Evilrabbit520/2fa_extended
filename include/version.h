/**
 * @file version.h
 *
 * Version injected at build time. CMake passes
 * -DTFA_VERSION="${PROJECT_VERSION}" (see CMakeLists.txt); when the project is
 * built by hand the fallback below applies.
 */

#ifndef TFA_VERSION_H__
#define TFA_VERSION_H__

#ifndef TFA_VERSION
#define TFA_VERSION "1.0.0"
#endif

#endif // TFA_VERSION_H__
