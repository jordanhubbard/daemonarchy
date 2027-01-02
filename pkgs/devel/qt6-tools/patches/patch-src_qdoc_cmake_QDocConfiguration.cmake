Supply the version of LLVM we are intending to use via QDOC_USER_CLANG_VERSION,
a custom CMake varible derived from LLVM_VERSION in the port Makefile instead of
iterating through all potential candidates. This avoids mismatches during the
configure stage when a user has a version of LLVM installed greater than what is
set in DEFAULT_VERSIONS.

PR: 287430

--- src/qdoc/cmake/QDocConfiguration.cmake.orig
+++ src/qdoc/cmake/QDocConfiguration.cmake
@@ -11,6 +11,9 @@
     "23.1" "22.1" "21.1" "20.1" "19.1" "18.1" "17.0.6"
 )
 
+# Try user-selected version of Clang first
+list(PREPEND QDOC_SUPPORTED_CLANG_VERSIONS "${QDOC_USER_CLANG_VERSION}")
+
 # Check for QDoc coverage dependencies
 find_program(LCOV_EXECUTABLE lcov DOC "Path to lcov executable")
 set(QDOC_COVERAGE_DEPS_FOUND FALSE)
