# HARDLINE game modules (QVM bytecode) and the pk3 files the engine loads.
include(utils/qvm_tools)

set(HL ${CMAKE_SOURCE_DIR}/src)
set(HL_COMMON ${HL}/shared/hl_weapons.c ${HL}/shared/hl_rank.c ${HL}/shared/hl_unlocks.c ${HL}/q3/bg_lib.c ${HL}/q3/q_math.c ${HL}/q3/q_shared.c)
set(HL_PMOVE ${HL}/shared/bg_pmove.c ${HL}/shared/bg_slidemove.c ${HL}/shared/hl_bg.c)

# The file holding vmMain must come first in each list.
add_qvm(qagameqvm DEFINITIONS QAGAME OUTPUT_NAME qagame SOURCES
    ${HL}/game/g_main.c ${HL}/game/g_client.c ${HL}/game/g_combat.c ${HL}/game/g_streaks.c ${HL}/game/g_snd.c ${HL}/game/g_bot.c
    ${HL_PMOVE} ${HL_COMMON} ${HL}/q3/g_syscalls.asm)
add_qvm(cgameqvm DEFINITIONS CGAME OUTPUT_NAME cgame SOURCES
    ${HL}/cgame/cg_main.c ${HL}/cgame/cg_view.c ${HL}/cgame/cg_hud.c ${HL}/cgame/cg_killcam.c
    ${HL_PMOVE} ${HL_COMMON} ${HL}/q3/cg_syscalls.asm)
add_qvm(uiqvm DEFINITIONS UI OUTPUT_NAME ui SOURCES
    ${HL}/ui/ui_entry.c ${HL}/ui/ui_main.c ${HL_COMMON} ${HL}/q3/ui_syscalls.asm)

set(HL_STAGE ${CMAKE_BINARY_DIR}/qvm)
set(HL_OUT ${CMAKE_BINARY_DIR}/$<CONFIG>/${BASEGAME})
add_custom_target(hardline_data ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory ${HL_OUT}
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/config/default.cfg ${HL_STAGE}/default.cfg
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR} -DCFG=${HL_STAGE}/default.cfg -P ${CMAKE_SOURCE_DIR}/cmake/version.cmake
    COMMAND ${CMAKE_COMMAND} -E chdir ${HL_STAGE} ${CMAKE_COMMAND} -E tar cf ${HL_OUT}/hardline-code.pk3 --format=zip vm default.cfg
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/data/hardline-data.pk3 ${HL_OUT}/hardline-data.pk3
    VERBATIM)
add_dependencies(hardline_data qagameqvm cgameqvm uiqvm)

install(FILES ${HL_OUT}/hardline-code.pk3 ${HL_OUT}/hardline-data.pk3 DESTINATION ${BASEGAME})
