@echo off
setlocal enabledelayedexpansion

set BUILD_OUTPUT_PATH=build\docker-posix
set IMAGE_NAME=segatools-build-posix:latest
set CONTAINER_NAME=segatools-build-posix

docker build . -f Dockerfile.debian-posix -t %IMAGE_NAME%
if ERRORLEVEL 1 goto failure

docker rm -f %CONTAINER_NAME% > nul 2> nul
docker create --name %CONTAINER_NAME% %IMAGE_NAME% > nul
if ERRORLEVEL 1 goto failure

rd /s /q "!BUILD_OUTPUT_PATH!" 2> nul
mkdir "!BUILD_OUTPUT_PATH!"

docker cp %CONTAINER_NAME%:/segatools/build/zip-posix !BUILD_OUTPUT_PATH!
docker rm -f %CONTAINER_NAME% > nul

echo segatools Debian posix Docker build completed successfully.
goto finish

:failure
echo segatools Debian posix Docker build FAILED!

:finish
