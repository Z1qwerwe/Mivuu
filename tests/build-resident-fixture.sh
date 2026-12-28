#!/bin/sh
set -eu
make RESIDENT=1 -j8
arm-none-eabi-gcc -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -D__3DS__ -DMIVUU_RESIDENT -DMIVUU_HOME -Iresident -Isource -I"$DEVKITPRO/libctru/include" -c tests/resident_fixture.c -o build-resident/fixture.test
arm-none-eabi-gcc -specs=3dsx.specs -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -Wl,--wrap=titlesLoad,--wrap=residentCurrent,--wrap=residentTransfer,--wrap=residentPowerPressed,--wrap=residentHomePressed,--wrap=AM_GetTitleInfo build-resident/*.o -x none build-resident/fixture.test -L"$DEVKITPRO/libctru/lib" -L"$DEVKITPRO/portlibs/3ds/lib" -lcitro2d -lcitro3d -lmbedtls -lmbedx509 -lmbedcrypto -lctru -lm -o build-resident/fixture.elf
