#-------------------------------------------------------------------------------
# This file is part of the CMake build system for Tiny3D
#
# The contents of this file are placed in the public domain. 
# Feel free to make use of it in any way you like.
#-------------------------------------------------------------------------------



set(TINY3D_PLATFORM_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Platform/Include")
set(TINY3D_SYSTEM_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../System/Include")
set(TINY3D_LOG_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Log/Include")
set(TINY3D_UTILS_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Utils/Include")
set(TINY3D_FRAMEWORK_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Framework/Include")
set(TINY3D_MATH_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Math/Include")
set(TINY3D_CORE_INC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Core/Include")
set(TINY3D_DEP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../dependencies")


if (TINY3D_OS_DESKTOP)
	# libclang.dylib 与目标架构对不上时不编 rpp（例如只剩单一切片的旧包）。
	# macOS 上 rpp 优先链接当前 Xcode 的 libclang.dylib，找不到再回退仓库预编译版本。
	set(_tiny3d_build_rpp TRUE)
	if (TINY3D_OS_MACOSX AND CMAKE_OSX_ARCHITECTURES)
		set(_tiny3d_libclang "")
		execute_process(
			COMMAND xcrun --find clang
			OUTPUT_VARIABLE _tiny3d_xc_clang
			OUTPUT_STRIP_TRAILING_WHITESPACE
			ERROR_QUIET
		)
		if (_tiny3d_xc_clang)
			get_filename_component(_tiny3d_xc_bin "${_tiny3d_xc_clang}" DIRECTORY)
			get_filename_component(_tiny3d_xc_usr "${_tiny3d_xc_bin}" DIRECTORY)
			if (EXISTS "${_tiny3d_xc_usr}/lib/libclang.dylib")
				set(_tiny3d_libclang "${_tiny3d_xc_usr}/lib/libclang.dylib")
			endif ()
		endif ()
		if (NOT _tiny3d_libclang)
			set(_tiny3d_libclang "${TINY3D_DEP_DIR}/llvm/prebuilt/OSX/libclang.dylib")
		endif ()
		if (EXISTS "${_tiny3d_libclang}")
			execute_process(
				COMMAND lipo -archs "${_tiny3d_libclang}"
				OUTPUT_VARIABLE _tiny3d_libclang_arch
				OUTPUT_STRIP_TRAILING_WHITESPACE
			)
			foreach (_arch IN LISTS CMAKE_OSX_ARCHITECTURES)
				if (NOT _tiny3d_libclang_arch MATCHES "(^| )${_arch}( |$)")
					set(_tiny3d_build_rpp FALSE)
					message(STATUS "Skipping ReflectionPreprocessor (libclang [${_tiny3d_libclang_arch}] missing ${_arch})")
				endif ()
			endforeach ()
			unset(_arch)
		endif ()
		unset(_tiny3d_xc_clang)
		unset(_tiny3d_xc_bin)
		unset(_tiny3d_xc_usr)
		unset(_tiny3d_libclang)
		unset(_tiny3d_libclang_arch)
	endif ()
	if (_tiny3d_build_rpp)
		add_subdirectory(ReflectionPreprocessor)
	endif ()
	unset(_tiny3d_build_rpp)
	if (NOT TINY3D_BUILD_RTTR_TOOL)
		add_subdirectory(Common/ImgconvIPC)
		add_subdirectory(ImageConverter)
		add_subdirectory(MeshConverter)
		#add_subdirectory(MetaGenerator)
		# HLSLCross 必须在 ShaderCrossCompiler 之前：后者要用 HLSLCross 目标与 T3D_DXC_BINARY
		add_subdirectory(HLSLCross)
		add_subdirectory(ShaderCrossCompiler)
		add_subdirectory(BuiltinGenerator)
		add_subdirectory(BundleBuilder)
	endif (NOT TINY3D_BUILD_RTTR_TOOL)
endif (TINY3D_OS_DESKTOP)

