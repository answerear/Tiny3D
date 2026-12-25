#-------------------------------------------------------------------------------
# This file is part of the CMake build system for Tiny3D
#
# The contents of this file are placed in the public domain.
# Feel free to make use of it in any way you like.
#-------------------------------------------------------------------------------

if (APPLE)
    enable_language(OBJCXX)
endif ()

add_subdirectory(Runtime)

if (TINY3D_OS_MACOSX AND TINY3D_BUILD_EDITOR AND TARGET T3DCoreEditor)
    add_subdirectory(Editor)
endif ()

if (TINY3D_OS_MACOSX AND TINY3D_BUILD_TOOLS AND TARGET T3DCoreEditor)
    add_subdirectory(Console)
endif ()

if (TINY3D_OS_MACOSX AND TINY3D_BUILD_SAMPLES)
    add_subdirectory(Tests)
endif ()
