
@rem ==============================================================
@rem Generate VS2019 solution. ReflectionSettings.json is written by
@rem CMake from target properties, rpp runs at build time, and
@rem generated sources are pre-declared at configure time. Single
@rem configure pass only (no cct / nmake / compile_commands.json).
@rem
@rem See doc/todo/Reflection-Settings-CMake-Native-Design-todo.md
@rem ==============================================================

@rem ============ Setup MSVC environment (VS2019 / v142) ==========
@rem libclang relies on %INCLUDE% to locate MSVC / Windows SDK headers.
@rem CMake writes those paths into SystemIncludePath in ReflectionSettings.json;
@rem without them every translation unit fails with file not found.
@call "%~dp0setup-msvc-env.bat" "[16.0,17.0)" 14.29
@if not %ERRORLEVEL% == 0 goto end

@cd /d "%~dp0.."

@rem ==================== Clean previous artifacts =================
@rmdir /Q /S vs2019-x64 2>nul
@rmdir /Q /S lib 2>nul
@rmdir /Q /S bin 2>nul

@if exist vs2019-x64 (
	@echo.
	@echo [ERROR] vs2019-x64 delete failed. Close Visual Studio and retry.
	@cd Projects
	@goto end
)

@mkdir vs2019-x64
@cd vs2019-x64

@rem TINY3D_BUILD_RTTR_TOOL=OFF: rpp and engine modules live in the same sln;
@rem module reflection targets depend on ReflectionPreprocessor for build order.
@cmake -G "Visual Studio 16 2019" -DTINY3D_BUILD_RTTR_TOOL=OFF -DTINY3D_COPY_RESOURCE=ON -DCMAKE_BUILD_TYPE=Debug ../
@if not %ERRORLEVEL% == 0 (
	@cd ../Projects
	@goto end
)

@if %ERRORLEVEL% == 0 (
	@cmake --open ../vs2019-x64
	@cd ../Projects
) else (
	@cd ../Projects
	@pause
)

:end
