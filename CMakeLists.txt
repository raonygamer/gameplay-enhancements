cmake_minimum_required(VERSION 3.25)
project(GameplayEnhancements VERSION 0.8.72 LANGUAGES C CXX)

if(NOT TARGET bFoundry::SDK)
    set(BRUNNER_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../bRunner" CACHE PATH "bRunner checkout with bFoundry")
    set(RUNNER_MODS_DIR "${CMAKE_BINARY_DIR}/mods" CACHE PATH "Build packages here")
    add_subdirectory("${BRUNNER_SOURCE_DIR}" bRunner EXCLUDE_FROM_ALL)
    include("${BRUNNER_SOURCE_DIR}/packages/bFoundry/cmake/FoundryMod.cmake")
endif()
if(NOT TARGET bMultiplayer::SDK)
    set(BMULTIPLAYER_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../bMultiplayer" CACHE PATH "bMultiplayer source checkout")
    add_subdirectory("${BMULTIPLAYER_SOURCE_DIR}" bMultiplayer EXCLUDE_FROM_ALL)
endif()
foundry_mods_dir(mods)
set(package "${mods}/gameplay-enhancements")

add_library(gameplay STATIC
    src/AK47Sight.cpp
    src/Air.cpp
    src/Completion.cpp
    src/CrackSound.cpp
    src/FlashProjection.cpp
    src/G36CSight.cpp
    src/GlockMesh.cpp
    src/IronSights.cpp
    src/LeanPose.cpp
    src/LeadIn.cpp
    src/MachCone.cpp
    src/M16Sight.cpp
    src/MP5Sight.cpp
    src/P90Sight.cpp
    src/MuzzleBlast.cpp
    src/NWave.cpp
    src/ProgressFile.cpp
    src/ProjectileTable.cpp
    src/PumpGrip.cpp
    src/RingSight.cpp
    src/SightMesh.cpp
    src/SPAS12Sight.cpp
    src/SPAS12World.cpp
    src/SlotOrder.cpp
    src/SniperShot.cpp
    src/WeaponMotion.cpp)
target_link_libraries(gameplay PUBLIC bFoundry::SDK)
target_compile_features(gameplay PUBLIC cxx_std_23)
target_include_directories(gameplay PUBLIC include)
set_target_properties(gameplay PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
if(NOT MSVC)
    target_compile_options(gameplay PRIVATE -Wall -Wextra -Wpedantic -Werror=shadow)
endif()

add_library(GameplayEnhancements SHARED
    src/Mod.cpp
    src/multiplayer/CampaignRules.cpp
    src/WeaponSettings.cpp
    src/WeaponRewards.cpp
    src/WeaponMaterials.cpp
    src/Lean.cpp
    src/InsaneProgress.cpp
    src/ProgressSave.cpp
    src/InsaneRun.cpp
    src/InsaneMenu.cpp
    src/InsaneCombat.cpp
    src/RankStar.cpp
    src/ProjectileSpeed.cpp
    src/SoundTravel.cpp
    src/AirAbsorption.cpp
    src/SupersonicCrack.cpp
    src/MuzzlePlayback.cpp
    src/MuzzleFlash.cpp
    src/ThirdSlot.cpp)
# Use the host compiler from the same toolchains as bGraphics or Android. The small
# programs ship with the library so the draw hook never has to open files or compile GLSL.
find_program(GAMEPLAY_GLSLC glslc HINTS "$ENV{VULKAN_SDK}/Bin"
    "$ENV{ANDROID_NDK_HOME}/shader-tools/linux-x86_64" "$ENV{ANDROID_NDK_HOME}/shader-tools/windows-x86_64"
    NO_CMAKE_FIND_ROOT_PATH REQUIRED)
foreach(stage Muzzle.vert Muzzle.frag Vent.vert Vent.frag Ring.vert Ring.frag Collector.vert Collector.frag)
    set(source "${CMAKE_CURRENT_SOURCE_DIR}/assets/shaders/${stage}")
    set(output "${CMAKE_CURRENT_BINARY_DIR}/shaders/${stage}.inc")
    add_custom_command(OUTPUT "${output}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/shaders"
        COMMAND "${GAMEPLAY_GLSLC}" -O --target-env=vulkan1.1 -mfmt=c "${source}" -o "${output}"
        DEPENDS "${source}" VERBATIM)
    target_sources(GameplayEnhancements PRIVATE "${output}")
endforeach()
target_include_directories(GameplayEnhancements PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/shaders")

configure_file(assets/translations/menu.json "${package}/assets/translations/menu.json" COPYONLY)
foreach(file glock.uv glock.bin)
    configure_file("assets/textures/${file}" "${package}/assets/textures/${file}" COPYONLY)
    set_property(TARGET GameplayEnhancements APPEND PROPERTY LINK_DEPENDS "${package}/assets/textures/${file}")
endforeach()
configure_file(assets/guns.json "${package}/assets/guns.json" COPYONLY)
configure_file(assets/projectiles.json "${package}/assets/projectiles.json" COPYONLY)
configure_file(LICENSE "${package}/LICENSE" COPYONLY)
set_property(TARGET GameplayEnhancements APPEND PROPERTY LINK_DEPENDS "${package}/mod.json" "${package}/assets/translations/menu.json"
    "${package}/assets/projectiles.json" "${package}/assets/guns.json" "${package}/LICENSE")
target_link_libraries(GameplayEnhancements PRIVATE gameplay bMultiplayer::SDK)
set_target_properties(GameplayEnhancements PROPERTIES SKIP_BUILD_RPATH ON CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
if(NOT MSVC)
    target_compile_options(GameplayEnhancements PRIVATE -Wall -Wextra -Wpedantic -Werror=shadow -Wno-missing-field-initializers)
    target_link_options(GameplayEnhancements PRIVATE "LINKER:--no-undefined" "LINKER:--exclude-libs,ALL")
endif()
foundry_add_mod(GameplayEnhancements ID gameplay-enhancements LIBRARY GameplayEnhancements UUID b6f892dd-423f-484b-a563-52e81e95be9a
    NAME "Gameplay+" AUTHOR rydev DESCRIPTION "Adds INSANE difficulty, bullet travel time, sound delay, supersonic cracks and first-person muzzle flashes."
    MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/mod.json.in" PACKAGE_DIR "${package}")
add_custom_command(TARGET GameplayEnhancements POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E tar cf "${CMAKE_BINARY_DIR}/gameplay-enhancements@${PROJECT_VERSION}.bmod"
        --format=zip mod.json lib LICENSE assets
    WORKING_DIRECTORY "${package}" VERBATIM)

option(GAMEPLAY_BUILD_TESTS "Build Gameplay+ tests" ${PROJECT_IS_TOP_LEVEL})
if(GAMEPLAY_BUILD_TESTS)
    enable_testing()
    add_executable(GameplayCampaignRulesTests tests/CampaignRulesTest.cpp src/multiplayer/CampaignRules.cpp)
    target_include_directories(GameplayCampaignRulesTests PRIVATE include "$<TARGET_PROPERTY:bMultiplayer::SDK,INTERFACE_INCLUDE_DIRECTORIES>")
    target_compile_features(GameplayCampaignRulesTests PRIVATE cxx_std_23)
    add_test(NAME gameplay-campaign-rules COMMAND GameplayCampaignRulesTests)
    add_executable(GameplayIronSightsTests tests/IronSightsTest.cpp)
    target_link_libraries(GameplayIronSightsTests PRIVATE gameplay)
    add_test(NAME gameplay-iron-sights COMMAND GameplayIronSightsTests)
    add_executable(GameplayWeaponRewardsTests tests/WeaponRewardsTest.cpp)
    target_link_libraries(GameplayWeaponRewardsTests PRIVATE gameplay)
    target_include_directories(GameplayWeaponRewardsTests PRIVATE "$<TARGET_PROPERTY:bMultiplayer::SDK,INTERFACE_INCLUDE_DIRECTORIES>")
    add_test(NAME gameplay-weapon-rewards COMMAND GameplayWeaponRewardsTests)
    add_executable(GameplayLeanTests tests/LeanTest.cpp)
    target_link_libraries(GameplayLeanTests PRIVATE gameplay)
    add_test(NAME gameplay-lean COMMAND GameplayLeanTests)
    add_executable(GameplayGlockMeshTests tests/GlockMeshTest.cpp)
    target_link_libraries(GameplayGlockMeshTests PRIVATE gameplay)
    add_test(NAME gameplay-glock-mesh COMMAND GameplayGlockMeshTests "${CMAKE_CURRENT_SOURCE_DIR}/assets/textures/glock.uv")
    add_executable(GameplaySightMeshTests tests/SightMeshTest.cpp)
    target_link_libraries(GameplaySightMeshTests PRIVATE gameplay)
    add_test(NAME gameplay-sight-mesh COMMAND GameplaySightMeshTests)
    add_executable(GameplayWorldSightTests tests/WorldSightTest.cpp)
    target_link_libraries(GameplayWorldSightTests PRIVATE gameplay)
    add_test(NAME gameplay-world-sight COMMAND GameplayWorldSightTests)
    add_executable(GameplayRingSightTests tests/RingSightTest.cpp)
    target_link_libraries(GameplayRingSightTests PRIVATE gameplay)
    add_test(NAME gameplay-ring-sight COMMAND GameplayRingSightTests)
    add_executable(GameplayPumpGripTests tests/PumpGripTest.cpp)
    target_link_libraries(GameplayPumpGripTests PRIVATE gameplay)
    add_test(NAME gameplay-pump-grip COMMAND GameplayPumpGripTests)
    add_executable(GameplayWeaponMotionTests tests/WeaponMotionTest.cpp)
    target_link_libraries(GameplayWeaponMotionTests PRIVATE gameplay)
    add_test(NAME gameplay-weapon-motion COMMAND GameplayWeaponMotionTests)
    add_executable(GameplayFlashProjectionTests tests/FlashProjectionTest.cpp)
    target_link_libraries(GameplayFlashProjectionTests PRIVATE gameplay)
    add_test(NAME gameplay-flash-projection COMMAND GameplayFlashProjectionTests)
    add_executable(GameplayCompletionTests tests/CompletionTest.cpp)
    target_link_libraries(GameplayCompletionTests PRIVATE gameplay)
    add_test(NAME gameplay-completion COMMAND GameplayCompletionTests)
    add_executable(GameplayProgressFileTests tests/ProgressFileTest.cpp)
    target_link_libraries(GameplayProgressFileTests PRIVATE gameplay)
    add_test(NAME gameplay-progress-file COMMAND GameplayProgressFileTests)
    add_executable(GameplayProjectileTableTests tests/ProjectileTableTest.cpp)
    target_link_libraries(GameplayProjectileTableTests PRIVATE gameplay)
    add_test(NAME gameplay-projectile-table COMMAND GameplayProjectileTableTests "${CMAKE_CURRENT_SOURCE_DIR}/assets/projectiles.json")
    add_executable(GameplayDelayLineTests tests/DelayLineTest.cpp)
    target_link_libraries(GameplayDelayLineTests PRIVATE gameplay)
    add_test(NAME gameplay-delay-line COMMAND GameplayDelayLineTests)
    add_executable(GameplayLeadInTests tests/LeadInTest.cpp)
    target_link_libraries(GameplayLeadInTests PRIVATE gameplay)
    add_test(NAME gameplay-lead-in COMMAND GameplayLeadInTests)
    add_executable(GameplayAirTests tests/AirTest.cpp)
    target_link_libraries(GameplayAirTests PRIVATE gameplay)
    add_test(NAME gameplay-air COMMAND GameplayAirTests)
    add_executable(GameplayMachConeTests tests/MachConeTest.cpp)
    target_link_libraries(GameplayMachConeTests PRIVATE gameplay)
    add_test(NAME gameplay-mach-cone COMMAND GameplayMachConeTests)
    add_executable(GameplayNWaveTests tests/NWaveTest.cpp)
    target_link_libraries(GameplayNWaveTests PRIVATE gameplay)
    add_test(NAME gameplay-n-wave COMMAND GameplayNWaveTests)
    add_executable(GameplayMuzzlePreview EXCLUDE_FROM_ALL tools/MuzzlePreview.cpp)
    target_link_libraries(GameplayMuzzlePreview PRIVATE gameplay)
    add_executable(GameplayMuzzleBlastTests tests/MuzzleBlastTest.cpp)
    target_link_libraries(GameplayMuzzleBlastTests PRIVATE gameplay)
    add_test(NAME gameplay-muzzle-blast COMMAND GameplayMuzzleBlastTests "${CMAKE_CURRENT_SOURCE_DIR}/assets")
    add_executable(GameplayCrackSoundTests tests/CrackSoundTest.cpp)
    target_link_libraries(GameplayCrackSoundTests PRIVATE gameplay)
    add_test(NAME gameplay-crack-sound COMMAND GameplayCrackSoundTests)
    add_executable(GameplaySniperShotTests tests/SniperShotTest.cpp)
    target_link_libraries(GameplaySniperShotTests PRIVATE gameplay)
    add_test(NAME gameplay-sniper-shot COMMAND GameplaySniperShotTests)
    add_executable(GameplaySlotOrderTests tests/SlotOrderTest.cpp)
    target_link_libraries(GameplaySlotOrderTests PRIVATE gameplay)
    add_test(NAME gameplay-slot-order COMMAND GameplaySlotOrderTests)
endif()
