# SPDX-License-Identifier: BSD-3-Clause
# NativeExtras.Background: BackgroundTask, time to finish something after the app left the
# foreground (UIApplication's background task on iOS; nothing to ask for elsewhere).
# Standalone: no dependency on the other modules.
if(IOS)
    set(platform_sources backgroundtask_ios.mm)
else()
    set(platform_sources backgroundtask_stub.cpp)
endif()

nativeextras_add_module(Background
    SOURCES backgroundtask.h backgroundtask.cpp ${platform_sources}
)

if(IOS)
    nativeextras_ios_backend(NativeExtrasBackground backgroundtask_ios.mm)
    target_link_libraries(NativeExtrasBackground PRIVATE "-framework UIKit")
endif()
