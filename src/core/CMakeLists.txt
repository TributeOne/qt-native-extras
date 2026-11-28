# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Core: the frame clock the other modules animate on, and frame measurement.
if(IOS)
    set(platform_sources framelog_ios.mm framelog_p.h)
else()
    set(platform_sources framelog_stub.cpp)
endif()

nativeextras_add_module(Core
    SOURCES frameclock.h frameclock.cpp framelog.h framelog.cpp ${platform_sources}
)

if(IOS)
    nativeextras_ios_backend(NativeExtrasCore framelog_ios.mm)
    target_link_libraries(NativeExtrasCore PRIVATE "-framework UIKit" "-framework QuartzCore")
endif()
