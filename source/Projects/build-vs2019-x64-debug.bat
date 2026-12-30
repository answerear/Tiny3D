
@rem ==============================================================
@rem VS2019 Debug full build: configure + cmake --build for engine,
@rem tools, and samples.
@rem
@rem For daily IDE opening use generate-vs2019-x64-debug.bat (sln only).
@rem ==============================================================

@call "%~dp0setup-msvc-env.bat" "[16.0,17.0)" 14.29
@if not %ERRORLEVEL% == 0 goto end

@cd /d "%~dp0.."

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

@cmake -G "Visual Studio 16 2019" -DTINY3D_BUILD_RTTR_TOOL=OFF -DTINY3D_COPY_RESOURCE=ON -DCMAKE_BUILD_TYPE=Debug ../
@if not %ERRORLEVEL% == 0 (
	@cd ../Projects
	@goto end
)

@rem Omit -m: both 14-ResourceApp and 16-SkyboxApp POST_BUILD steps run
@rem bundlebuilder against the same assets/samples/bundle and copy to the
@rem same output directory; parallel builds race and fail with MSB3073.
@cmake --build . --config Debug

@if %ERRORLEVEL% == 0 (
	@cmake --open ../vs2019-x64
	@cd ../Projects
) else (
	@cd ../Projects
	@pause
)

:end
