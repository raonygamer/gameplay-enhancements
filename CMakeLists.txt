cmake_minimum_required(VERSION 3.25)
project(GameplayEnhancements VERSION 0.8.100 LANGUAGES C CXX)

if(NOT TARGET bFoundry::SDK)
    set(BRUNNER_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../bRunner" CACHE PATH "bRunner checkout with bFoundry")
    set(RUNNER_MODS_DIR "${CMAKE_BINARY_DIR}/mods" CACHE PATH "Build packages here")
    add_subdirectory("${BRUNNER_SOURCE_DIR}" bRunner EXCLUDE_FROM_ALL)
    include("${BRUNNER_SOURCE_DIR}/packages/bFoundry/cmake/FoundryMod.cmake")
endif()
foundry_mods_dir(mods)
set(package "${mods}/gameplay-enhancements")

add_library(gameplay OBJECT
    src/ai/Contact.cpp
    src/ai/CornerPeek.cpp
    src/ai/HabitRecord.cpp
    src/ai/Reaction.cpp
    src/ai/Squad.cpp
    src/AK47Sight.cpp
    src/Air.cpp
    src/Completion.cpp
    src/CrackSound.cpp
    src/FlashProjection.cpp
    src/G36CSight.cpp
    src/GlockMesh.cpp
    src/material/Blocks.cpp
    src/material/GoldBake.cpp
    src/material/GoldMaterial.cpp
    src/material/WeaponMesh.cpp
    src/material/WeaponSurface.cpp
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
    src/Sprint.cpp
    src/WeaponMotion.cpp)
target_link_libraries(gameplay PUBLIC bFoundry::SDK)
target_compile_definitions(gameplay PRIVATE GAMEPLAY_BUILD)
target_compile_features(gameplay PUBLIC cxx_std_23)
target_include_directories(gameplay PUBLIC include)
set_target_properties(gameplay PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
if(NOT MSVC)
    target_compile_options(gameplay PRIVATE -Wall -Wextra -Wpedantic -Werror=shadow)
endif()

add_library(GameplayEnhancements SHARED
    src/Mod.cpp
    src/ai/SoldierAnimator.cpp
    src/ai/SquadTactics.cpp
    src/network/CampaignRules.cpp
    src/network/SoldierLean.cpp
    src/WeaponSettings.cpp
    src/WeaponRewards.cpp
    src/WeaponMaterials.cpp
    src/material/WeaponDetail.cpp
    src/PlayerMovement.cpp
    src/InsaneProgress.cpp
    src/ProgressSave.cpp
    src/InsaneRun.cpp
    src/InsaneMenu.cpp
    src/InsaneCombat.cpp
    src/encounters/EncounterDirector.cpp
    src/encounters/EncounterPlan.cpp
    src/encounters/Veblensk.cpp
    src/encounters/Museum.cpp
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
foreach(stage Muzzle.vert Muzzle.frag Vent.vert Vent.frag Ring.vert Ring.frag Collector.vert Collector.frag Silver.frag)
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
foreach(file glock.uv glock.bin gold.mask)
    configure_file("assets/textures/${file}" "${package}/assets/textures/${file}" COPYONLY)
    set_property(TARGET GameplayEnhancements APPEND PROPERTY LINK_DEPENDS "${package}/assets/textures/${file}")
endforeach()
configure_file(assets/guns.json "${package}/assets/guns.json" COPYONLY)
configure_file(assets/projectiles.json "${package}/assets/projectiles.json" COPYONLY)
configure_file(LICENSE "${package}/LICENSE" COPYONLY)
set_property(TARGET GameplayEnhancements APPEND PROPERTY LINK_DEPENDS "${package}/mod.json" "${package}/assets/translations/menu.json"
    "${package}/assets/projectiles.json" "${package}/assets/guns.json" "${package}/LICENSE")
add_library(GameplayEnhancements::SDK ALIAS GameplayEnhancements)
target_include_directories(GameplayEnhancements PUBLIC include)
target_compile_definitions(GameplayEnhancements PRIVATE GAMEPLAY_BUILD)
target_link_libraries(GameplayEnhancements PRIVATE gameplay PUBLIC bFoundry::SDK)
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

brunner_test_option(GAMEPLAY_BUILD_TESTS "Build Gameplay+ tests")
if(GAMEPLAY_BUILD_TESTS)
    enable_testing()
    brunner_add_test(gameplay-campaign-rules tests/CampaignRulesTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-campaign-session tests/CampaignSessionTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-iron-sights tests/IronSightsTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-weapon-rewards tests/WeaponRewardsTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-squad tests/SquadTest.cpp SOURCES tests/CornerPeekTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-lean tests/LeanTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-sprint tests/SprintTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-gold-material tests/GoldMaterialTest.cpp
        LIBRARIES GameplayEnhancements::SDK
        ARGUMENT "${CMAKE_CURRENT_SOURCE_DIR}/assets/textures/gold.mask")
    brunner_add_test(gameplay-weapon-detail tests/WeaponMeshTest.cpp SOURCES tests/WeaponSurfaceTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-glock-mesh tests/GlockMeshTest.cpp
        LIBRARIES GameplayEnhancements::SDK
        ARGUMENT "${CMAKE_CURRENT_SOURCE_DIR}/assets/textures/glock.uv")
    brunner_add_test(gameplay-sight-mesh tests/SightMeshTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-world-sight tests/WorldSightTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-ring-sight tests/RingSightTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-pump-grip tests/PumpGripTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-weapon-motion tests/WeaponMotionTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-flash-projection tests/FlashProjectionTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-completion tests/CompletionTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-progress-file tests/ProgressFileTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-projectile-table tests/ProjectileTableTest.cpp
        LIBRARIES GameplayEnhancements::SDK
        ARGUMENT "${CMAKE_CURRENT_SOURCE_DIR}/assets/projectiles.json")
    brunner_add_test(gameplay-delay-line tests/DelayLineTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-lead-in tests/LeadInTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-air tests/AirTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-mach-cone tests/MachConeTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-n-wave tests/NWaveTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-muzzle-blast tests/MuzzleBlastTest.cpp LIBRARIES GameplayEnhancements::SDK ARGUMENT "${CMAKE_CURRENT_SOURCE_DIR}/assets")
    brunner_add_test(gameplay-crack-sound tests/CrackSoundTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-sniper-shot tests/SniperShotTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-slot-order tests/SlotOrderTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-encounters tests/EncounterPlanTest.cpp LIBRARIES GameplayEnhancements::SDK)
    brunner_add_test(gameplay-museum tests/MuseumTest.cpp LIBRARIES GameplayEnhancements::SDK)
    add_executable(GameplayMuzzlePreview EXCLUDE_FROM_ALL tools/MuzzlePreview.cpp)
    target_link_libraries(GameplayMuzzlePreview PRIVATE GameplayEnhancements::SDK)
    if(WIN32)
        set_target_properties(GameplayMuzzlePreview PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tools")
        add_custom_command(TARGET GameplayMuzzlePreview POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different $<TARGET_RUNTIME_DLLS:GameplayMuzzlePreview> $<TARGET_FILE_DIR:GameplayMuzzlePreview>
            COMMAND_EXPAND_LISTS VERBATIM)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        # Load the SDK libraries up front, as the runner does before it opens the mod.
        target_link_options(GameplayMuzzlePreview PRIVATE "LINKER:--no-as-needed")
    endif()
endif()
