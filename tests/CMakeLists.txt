add_executable(umoria_unit_tests unit/unit_tests.cpp)
target_link_libraries(umoria_unit_tests PRIVATE umoria_core)
target_include_directories(umoria_unit_tests PRIVATE support)
set_target_properties(umoria_unit_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set(UMORIA_TEST_WARNING_FLAGS -Wall -Wextra -Wshadow)
else ()
    set(UMORIA_TEST_WARNING_FLAGS)
endif ()
target_compile_options(umoria_unit_tests PRIVATE ${UMORIA_TEST_WARNING_FLAGS})
set(unit_scenarios rng dice bits numbers strings keypad geometry visibility scores clock player-magic game-core player-stat-tables inventory-core game-run-tables data-tables terminal-exit-message check-helper-errors)
if (NOT WIN32)
    list(APPEND unit_scenarios paths login-fallback)
endif ()
foreach (scenario ${unit_scenarios})
    add_test(NAME unit.${scenario} COMMAND "${CMAKE_COMMAND}"
        "-DPROGRAM=$<TARGET_FILE:umoria_unit_tests>" "-DSCENARIO=${scenario}" "-DNAME=unit.${scenario}"
        "-DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/work" "-DTIMEOUT=8"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/support/run_headless.cmake")
    set_tests_properties(unit.${scenario} PROPERTIES LABELS "unit" TIMEOUT 10)
endforeach ()
add_test(NAME unit.unknown-scenario COMMAND "${CMAKE_COMMAND}"
    "-DPROGRAM=$<TARGET_FILE:umoria_unit_tests>" "-DSCENARIO=unknown-scenario" "-DNAME=unit.unknown-scenario"
    "-DEXPECT=Unknown scenario: unknown-scenario" "-DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/work"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/support/run_expected_failure.cmake")
set_tests_properties(unit.unknown-scenario PROPERTIES LABELS "unit" TIMEOUT 10)

# Headless gameplay and screen tests are portable and require no terminal or Python.
add_library(umoria_test_support STATIC support/memory_terminal.cpp support/game_driver.cpp support/world_builder.cpp support/game_invariants.cpp)
target_link_libraries(umoria_test_support PUBLIC umoria_core)
target_include_directories(umoria_test_support PUBLIC support)
target_compile_options(umoria_test_support PRIVATE ${UMORIA_TEST_WARNING_FLAGS})
add_executable(umoria_gameplay_tests
    gameplay/gameplay_main.cpp
    gameplay/gameplay_common.cpp
    gameplay/gameplay_world.cpp
    gameplay/gameplay_movement.cpp
    gameplay/gameplay_items.cpp
    gameplay/gameplay_magic.cpp
    gameplay/gameplay_combat.cpp
    gameplay/gameplay_stores.cpp
    support/fixed_clock.cpp)
target_link_libraries(umoria_gameplay_tests PRIVATE umoria_test_support)
target_compile_options(umoria_gameplay_tests PRIVATE ${UMORIA_TEST_WARNING_FLAGS})
set_target_properties(umoria_gameplay_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")

add_executable(umoria_headless_tests headless/headless_tests.cpp support/fixed_clock.cpp)
target_link_libraries(umoria_headless_tests PRIVATE umoria_test_support)
target_compile_options(umoria_headless_tests PRIVATE ${UMORIA_TEST_WARNING_FLAGS})
set_target_properties(umoria_headless_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
function(add_headless_test name target scenario)
    add_test(NAME ${name} COMMAND "${CMAKE_COMMAND}"
        "-DPROGRAM=$<TARGET_FILE:${target}>" "-DSCENARIO=${scenario}" "-DNAME=${name}"
        "-DRESOURCES=${CMAKE_BINARY_DIR}/umoria" "-DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        "-DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/work" ${ARGN}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/support/run_headless.cmake")
    set_tests_properties(${name} PROPERTIES LABELS "headless" TIMEOUT 25)
endfunction()
foreach (scenario
        character-create character-create-female character-create-exit character-create-troll character-create-dwarf-priest object-compaction ui-string-input ui-eof-input ui-eof-before-character ui-eof-panic-save ui-eof-panic-save-failure game-save-negative-turn score-coverage identification-edges player-misc-edges player-door-actions player-tunnel-rubble player-disarm-traps player-disarm-blocked player-disarm-floor-roll player-disarm-chest-roll player-search-edges player-search-trap player-open-chest-lock player-open-chest-confused player-open-chest-fail player-object-blocked player-spell-learning player-spell-count player-math-edges player-rest-edges player-takeoff-positions game-start-quit game-start-new game-start-mage game-start-priest game-no-pickup-directions game-inventory-command-resume game-timer-expirations game-enchantment-detection game-session-boundaries game-door-jam-nondoor game-poison-adjustments game-status-branches game-food-fainting ui-render-states look-basic game-options game-direction player-stats inventory-drop-core inventory-attacks item-description-corpus item-identification-state item-inscribe-empty item-inscribe-apply item-inscribe-replace item-inscribe-cancel-entry item-inscribe-cancel-selection item-inscribe-long-description file-help file-help-missing file-splash file-death file-random-objects file-random-objects-cancel file-random-objects-invalid-count file-random-objects-invalid-level-range file-random-objects-cancel-count file-random-objects-cancel-file file-random-objects-invalid-level-text file-random-objects-invalid-count-text file-random-objects-empty-filename file-random-objects-count-cap file-random-objects-open-failure movement movement-passive-search corridor junction corner door-stop door-ignore run-stop-object run-ignore-invisible-trap corner-no-cut monster-stop store-browse-pages store-browse-entire store-browse-toggle store-purchase-select-cancel store-purchase-no-gold-kick store-purchase-haggle-kick store-purchase-haggle-adjustment-insult store-purchase-haggle-adjustment-retry store-general store-armory store-weaponsmith store-temple store-alchemist store-magic store-closed store-purchase-empty store-purchase-fixed store-purchase-haggle store-purchase-haggle-stack store-purchase-haggle-cancel store-purchase-haggle-no-gold store-purchase-no-gold store-sell-empty store-sell-ration store-sell-ration-cancel-haggle store-sell-ration-first-page store-sell-ration-insert-first-page store-sell-ration-insert-second-page save-roundtrip load-fixture load-upstream-fixture load-alive-attempt load-old-version missing-save
        trigger-trap-open-pit trigger-trap-open-pit-free-fall trigger-trap-arrow trigger-trap-covered-pit trigger-trap-covered-pit-free-fall trigger-trap-sleeping-gas trigger-trap-sleeping-gas-free-action trigger-trap-sleeping-gas-paralyzed
        trigger-trap-hidden-object trigger-trap-teleport trigger-trap-trap-door trigger-trap-trap-door-free-fall trigger-trap-rockfall trigger-trap-rockfall-on-trap
        trigger-trap-summon trigger-trap-fire trigger-trap-acid trigger-trap-poison-gas
        trigger-trap-blinding-gas trigger-trap-confuse-gas trigger-trap-arrow-miss trigger-trap-slow-dart trigger-trap-slow-dart-free-action trigger-trap-slow-dart-miss
        trigger-trap-strength-dart trigger-trap-strength-dart-weakens trigger-trap-strength-dart-miss trigger-trap-corroding-gas
        trigger-trap-constitution-dart trigger-trap-constitution-dart-saps trigger-trap-constitution-dart-miss trigger-trap-unknown
        pickup-item-gold pickup-prompt-no pickup-prompt-yes pickup-overweight-no pickup-overweight-yes pickup-full-pack
        counted-movement invalid-counted-command alternate-control-command alternate-control-invalid wizard-toggle-command
        movement-confused movement-stay movement-find-visible-monster movement-panel-transition movement-blocked-door movement-blocked-rubble movement-light-room movement-lit-doorway run-blind run-blocked run-find-blocked run-find-boundary-blocked run-find-edge-wall run-find-deep-left run-find-deep-right run-find-deep-both run-find-short-left run-find-short-right run-find-short-both run-find-short-none run-corner-cut run-corner-no-cut run-corner-examine-no-cut run-corner-potential run-nonadjacent-open run-open-area run-open-break-left run-open-break-right run-open-area-wall-change run-open-area-reverse-change run-safety-limit run-ignore-secret-door
        equipment-wield lamp-refill-not-lamp lamp-refill-no-oil lamp-refill-less-half lamp-refill-half lamp-refill-more-half lamp-refill-overflow examine-book-empty examine-book-wrong-class examine-book-blind examine-book-no-light examine-book-confused
        spell-phase-door mage-no-book mage-not-mage mage-blind mage-no-light mage-confused mage-cancel-book mage-cancel-spell mage-unknown mage-failure mage-faint-health mage-magic-missile mage-detect-monsters mage-light-area mage-cure-light mage-cure-poison mage-stinking-cloud mage-identify mage-sleep-all mage-word-of-destruction mage-create-food mage-create-food-occupied mage-wall-to-mud mage-sleep-monster mage-speed-monster mage-haste-self mage-out-of-mana
        prayer-empty-pack prayer-no-holy-book prayer-non-priest prayer-blind prayer-no-light prayer-confused
        prayer-cancel-book prayer-no-prayers prayer-cancel-spell prayer-cure-light-wounds prayer-remove-fear prayer-bless prayer-resist-heat-cold prayer-fatigue prayer-concentration
        prayer-detect-evil prayer-call-light prayer-find-traps prayer-find-doors prayer-slow-poison prayer-blind-creature prayer-blind-creature-cancel prayer-portal prayer-cure-medium prayer-sanctuary prayer-chant prayer-create-food prayer-create-food-occupied prayer-remove-curse prayer-neutralize-poison
        prayer-orb prayer-orb-cancel prayer-repeat prayer-cure-serious prayer-sense-invisible prayer-protect-evil prayer-earthquake prayer-map-area prayer-cure-critical prayer-turn-undead prayer-prayer prayer-dispel-undead prayer-heal prayer-dispel-evil prayer-glyph prayer-holy-word prayer-holy-word-extend
        scroll-phase-door scroll-teleport scroll-teleport-level scroll-teleport-level-floor scroll-empty-pack scroll-no-scroll scroll-no-light
        scroll-blind scroll-confused scroll-cancel scroll-detection scroll-trap-detection scroll-door-detection scroll-sleep-monster
        scroll-trap-creation scroll-door-creation scroll-darkness scroll-protection scroll-create-food scroll-blessing
        scroll-mass-genocide scroll-detect-invisible scroll-aggravate scroll-summon-monster scroll-summon-undead scroll-dispel-undead scroll-recharge scroll-genocide scroll-holy-chant scroll-holy-prayer scroll-destruction scroll-destroy-adjacent scroll-confuse-monster-existing scroll-no-equipment-basic scroll-no-equipment-advanced
        scroll-enchant-failures-basic scroll-enchant-failures-advanced scroll-identification-reward scroll-invalid-effect-flag
        scroll-composite scroll-no-effect-identification scroll-enchant-weapon scroll-enchant-weapon-hit scroll-enchant-weapon-damage scroll-enchant-weapon-out-of-range-hit scroll-enchant-weapon-out-of-range-damage scroll-enchant-weapon-composite-out-of-range scroll-enchant-weapon-bow scroll-enchant-weapon-composite-bow
        scroll-enchant-armor-ac scroll-enchant-armor scroll-enchant-armor-cursed-arm scroll-enchant-armor-cursed-outer scroll-enchant-armor-cursed-head scroll-enchant-armor-cursed-hands scroll-enchant-armor-cursed-feet
        scroll-curse-armor-first-arm scroll-curse-armor-first-outer scroll-curse-armor-first-head scroll-curse-armor-first-hands scroll-curse-armor-first-feet
        scroll-curse-armor-fallback-body scroll-curse-armor-fallback-arm scroll-curse-armor-fallback-outer scroll-curse-armor-fallback-head scroll-curse-armor-fallback-hands scroll-curse-armor-fallback-feet
        scroll-curse-armor scroll-identify scroll-identify-scroll scroll-identify-cancel scroll-remove-curse scroll-confuse-monster scroll-word-recall scroll-word-recall-pending scroll-curse-weapon
        trap-disarm trap-disarm-fail trap-disarm-status-penalties trap-disarm-trigger trap-disarm-empty trap-disarm-object trap-disarm-blocked trap-disarm-cancel
        chest-disarm-unidentified chest-disarm-not-trapped chest-disarm-success chest-disarm-success-unlocked chest-disarm-failed chest-disarm-trigger
        chest-trap-composite chest-trap-normal
        staff-empty-pack staff-no-staves staff-cancel staff-no-charges staff-failed-use staff-speed staff-speed-already staff-slow-already staff-no-effect staff-composite staff-effects staff-cure-poison staff-cure-confusion
        staff-no-charges-unknown staff-no-effect-unknown staff-chance-recovery staff-invalid-effect staff-identify-unknown staff-remove-curse
        wand-empty-pack wand-no-wands wand-cancel-item wand-cancel-direction wand-no-charges wand-failed-use wand-light wand-lightning-hit wand-monster-effects wand-stone-no-effect wand-all-effects wand-confused
        wand-no-charges-unknown wand-chance-recovery wand-invalid-effect wand-identify-unknown wand-wonder wand-no-effect-unknown
        quaff-empty-pack quaff-no-potions quaff-cancel quaff-water quaff-stat-gains quaff-stat-losses quaff-stat-restores quaff-stat-no-effect
        quaff-healing quaff-healing-no-effect quaff-bad-status quaff-existing-bad-status quaff-cures quaff-cures-no-effect
        quaff-experience quaff-experience-clamped quaff-experience-at-cap quaff-experience-loss quaff-experience-loss-large quaff-experience-loss-empty quaff-salt-water
        quaff-potion2-effects quaff-potion2-no-effect quaff-salt-water-low quaff-identification quaff-no-effect-identification quaff-invalid-effect-flag
        eat-empty-pack eat-no-food eat-cancel eat-ration-full eat-ration-bloat-partial eat-ration-bloat-whole
        eat-ration-negative-start eat-stack-portion eat-adverse-effects eat-cures eat-cure-no-effect
        eat-stat-restoration eat-stat-restoration-no-effect eat-first-aid eat-healing-foods eat-identification eat-invalid-effect-flag
        eat-full-health eat-poisonous-food eat-stat-loss
        tunnel-empty tunnel-other-object tunnel-no-tool tunnel-normal-weapon tunnel-granite tunnel-granite-fail
        tunnel-magma tunnel-magma-fail tunnel-quartz tunnel-quartz-fail tunnel-boundary
        tunnel-rubble tunnel-rubble-fail tunnel-rubble-found tunnel-secret-door tunnel-monster tunnel-confused tunnel-confused-stays tunnel-heavy-tool
        tunnel-permanent-room tunnel-permanent-room-empty tunnel-hidden-treasure
        bash-door-open bash-door-break bash-door-locked-open bash-door-locked-holds bash-door-off-balance bash-door-confused-open
        bash-monster-kill bash-monster-stun bash-monster-stun-cap bash-monster-max-hp-stun bash-monster-ignore
        bash-monster-miss bash-monster-hidden bash-monster-afraid
        bash-chest-destroy bash-chest-unlock bash-chest-locked-holds bash-chest-unlocked-holds
        bash-empty-space bash-wall bash-other-object bash-confused bash-cancel-direction
        jam-door-no-spikes jam-door-with-spikes jam-door-locked-single-spike jam-door-monster-blocks jam-door-open jam-door-not-door jam-door-cancel
        wizard-enter wizard-enter-noscore wizard-cure wizard-jump wizard-experience wizard-character-adjustment wizard-character-adjustment-boundaries wizard-command-dispatch wizard-command-branches wizard-drop-random-items wizard-summon-monster wizard-light wizard-generate-object wizard-generate-object-boundaries wizard-create-object-allocate wizard-create-object-abort wizard-create-object-invalid-numbers
        wizard-generate-object-cancel wizard-generate-object-invalid
        wizard-character-adjustment-cancel-1 wizard-character-adjustment-cancel-2 wizard-character-adjustment-cancel-3 wizard-character-adjustment-cancel-4 wizard-character-adjustment-cancel-5 wizard-character-adjustment-cancel-6 wizard-character-adjustment-cancel-7 wizard-character-adjustment-cancel-8 wizard-character-adjustment-cancel-9 wizard-character-adjustment-cancel-10 wizard-character-adjustment-cancel-11 wizard-character-adjustment-cancel-12 wizard-character-adjustment-cancel-13 wizard-character-adjustment-cancel-14 wizard-character-adjustment-cancel-15 wizard-character-adjustment-cancel-16
        wizard-create-object-cancel-1 wizard-create-object-cancel-2 wizard-create-object-cancel-3 wizard-create-object-cancel-4 wizard-create-object-cancel-5 wizard-create-object-cancel-6 wizard-create-object-cancel-7 wizard-create-object-cancel-8 wizard-create-object-cancel-9 wizard-create-object-cancel-10 wizard-create-object-cancel-11 wizard-create-object-cancel-12 wizard-create-object-cancel-13 wizard-create-object-cancel-14 wizard-create-object-cancel-15
        throw-empty throw-cancel-item throw-cancel-direction throw-arrow-hit throw-arrow-miss throw-hidden-kill throw-visible-kill throw-negative-damage throw-range throw-visible-travel throw-unlit-travel throw-blind-travel throw-outside-panel throw-wall throw-confused combat-hit combat-miss combat-confuse combat-kill combat-retaliation monster-breeding monster-undead-flee monster-exits-wall monster-spell-status-effects monster-spell-mana-drain monster-spell-summoning monster-spell-breaths monster-spell-teleports objects-compaction-at-capacity monsters-compaction-at-capacity monster-manager-edges monster-winning-placement monster-death-drops)
    add_headless_test(gameplay.${scenario} umoria_gameplay_tests ${scenario})
    set_tests_properties(gameplay.${scenario} PROPERTIES LABELS "headless;gameplay")
endforeach ()
add_headless_test(gameplay.store-command-branches umoria_gameplay_tests store-command-branches)
add_headless_test(gameplay.store-sell-full umoria_gameplay_tests store-sell-full)
add_headless_test(gameplay.store-sell-undesirable umoria_gameplay_tests store-sell-undesirable)
add_headless_test(gameplay.store-sell-cancel umoria_gameplay_tests store-sell-cancel)
add_headless_test(gameplay.store-sell-ration-insult umoria_gameplay_tests store-sell-ration-insult)
add_headless_test(gameplay.store-purchase-pack-full umoria_gameplay_tests store-purchase-pack-full)
add_headless_test(gameplay.recall-awareness-and-treasure umoria_gameplay_tests recall-awareness-and-treasure)
set_tests_properties(gameplay.recall-awareness-and-treasure PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.recall-display umoria_gameplay_tests recall-display)
add_headless_test(gameplay.recall-memory-branches umoria_gameplay_tests recall-memory-branches)
add_headless_test(gameplay.cast-mage-book-1 umoria_gameplay_tests cast-mage-book-1)
add_headless_test(gameplay.cast-mage-book-2 umoria_gameplay_tests cast-mage-book-2)
add_headless_test(gameplay.cast-mage-book-3 umoria_gameplay_tests cast-mage-book-3)
add_headless_test(gameplay.cast-mage-book-4 umoria_gameplay_tests cast-mage-book-4)
add_headless_test(gameplay.monster-multiply-eats-processed-prey umoria_gameplay_tests monster-multiply-eats-processed-prey)
add_headless_test(gameplay.monster-multiply-eats-pending-prey umoria_gameplay_tests monster-multiply-eats-pending-prey)
add_headless_test(gameplay.monster-adjacent-sleep-and-wake umoria_gameplay_tests monster-adjacent-sleep-and-wake)
add_headless_test(gameplay.monster-protection-from-evil umoria_gameplay_tests monster-protection-from-evil)
add_headless_test(gameplay.monster-opens-locked-door umoria_gameplay_tests monster-opens-locked-door)
add_headless_test(gameplay.monster-opens-secret-door umoria_gameplay_tests monster-opens-secret-door)
set_tests_properties(gameplay.monster-adjacent-sleep-and-wake gameplay.monster-protection-from-evil gameplay.monster-opens-locked-door gameplay.monster-opens-secret-door
    PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.monster-glyph-blocks-and-breaks umoria_gameplay_tests monster-glyph-blocks-and-breaks)
set_tests_properties(gameplay.monster-glyph-blocks-and-breaks PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.monster-confusing-hands-hit umoria_gameplay_tests monster-confusing-hands-hit)
add_headless_test(gameplay.monster-confusing-hands-resisted umoria_gameplay_tests monster-confusing-hands-resisted)
set_tests_properties(
    gameplay.monster-multiply-eats-processed-prey gameplay.monster-multiply-eats-pending-prey gameplay.monster-confusing-hands-hit gameplay.monster-confusing-hands-resisted
    PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.monster-sight-and-recall umoria_gameplay_tests monster-sight-and-recall)
add_headless_test(gameplay.monster-trapped-in-rock-survives umoria_gameplay_tests monster-trapped-in-rock-survives)
add_headless_test(gameplay.monster-trapped-in-rock-dies umoria_gameplay_tests monster-trapped-in-rock-dies)
set_tests_properties(gameplay.monster-sight-and-recall gameplay.monster-trapped-in-rock-survives
    gameplay.monster-trapped-in-rock-dies PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.monster-ai-and-attacks umoria_gameplay_tests monster-ai-and-attacks)
add_headless_test(gameplay.ui-inventory-commands umoria_gameplay_tests ui-inventory-commands)
add_headless_test(gameplay.throw-missiles-and-oil umoria_gameplay_tests throw-missiles-and-oil)
add_headless_test(gameplay.item-description-corpus-ext umoria_gameplay_tests item-description-corpus-ext)
add_headless_test(gameplay.store-haggle-cycles umoria_gameplay_tests store-haggle-cycles)
add_headless_test(gameplay.ui-inventory-edges umoria_gameplay_tests ui-inventory-edges)
add_headless_test(gameplay.throw-missiles-ext umoria_gameplay_tests throw-missiles-ext)
add_headless_test(gameplay.monster-spells-and-movement umoria_gameplay_tests monster-spells-and-movement)
add_headless_test(gameplay.store-auto-haggle-and-offers umoria_gameplay_tests store-auto-haggle-and-offers)
add_headless_test(gameplay.monster-special-behaviors umoria_gameplay_tests monster-special-behaviors)
add_headless_test(gameplay.spells-and-prayers-ext umoria_gameplay_tests spells-and-prayers-ext)
add_headless_test(gameplay.spells-elements-and-detect umoria_gameplay_tests spells-elements-and-detect)
add_headless_test(gameplay.monster-chasing-and-win umoria_gameplay_tests monster-chasing-and-win)
add_headless_test(gameplay.ui-inventory-submenus umoria_gameplay_tests ui-inventory-submenus)
add_headless_test(gameplay.identify-dungeon-symbols umoria_gameplay_tests identify-dungeon-symbols)
add_headless_test(gameplay.store-maintenance-and-bargain umoria_gameplay_tests store-maintenance-and-bargain)
add_headless_test(gameplay.wand-corpus-effects umoria_gameplay_tests wand-corpus-effects)
add_headless_test(gameplay.store-haggle-complete umoria_gameplay_tests store-haggle-complete)
add_headless_test(gameplay.store-haggle-large-offer umoria_gameplay_tests store-haggle-large-offer)
add_headless_test(gameplay.monster-all-attack-effects umoria_gameplay_tests monster-all-attack-effects)
add_headless_test(gameplay.spell-recharge-boundaries umoria_gameplay_tests spell-recharge-boundaries)
add_headless_test(gameplay.spell-area-monster-effects umoria_gameplay_tests spell-area-monster-effects)
add_headless_test(gameplay.spell-wall-to-mud-targets umoria_gameplay_tests spell-wall-to-mud-targets)
add_headless_test(gameplay.spell-room-light-cycle umoria_gameplay_tests spell-room-light-cycle)
add_headless_test(gameplay.spell-turn-visible-undead umoria_gameplay_tests spell-turn-visible-undead)
add_headless_test(gameplay.spell-menu-confirmation umoria_gameplay_tests spell-menu-confirmation)
add_headless_test(gameplay.spell-detection-hidden-tiles umoria_gameplay_tests spell-detection-hidden-tiles)
set_tests_properties(gameplay.spell-menu-confirmation gameplay.spell-detection-hidden-tiles PROPERTIES LABELS "headless;gameplay")
set_tests_properties(gameplay.spell-recharge-boundaries gameplay.spell-area-monster-effects gameplay.spell-wall-to-mud-targets gameplay.spell-room-light-cycle gameplay.spell-turn-visible-undead PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.spell-directional-disarm umoria_gameplay_tests spell-directional-disarm)
add_headless_test(gameplay.spell-build-wall-monsters umoria_gameplay_tests spell-build-wall-monsters)
add_headless_test(gameplay.spell-earthquake-embedded-target umoria_gameplay_tests spell-earthquake-embedded-target)
add_headless_test(gameplay.spell-earthquake-phasing-target umoria_gameplay_tests spell-earthquake-phasing-target)
add_headless_test(gameplay.spell-earthquake-mobile-target umoria_gameplay_tests spell-earthquake-mobile-target)
set_tests_properties(gameplay.spell-directional-disarm gameplay.spell-build-wall-monsters gameplay.spell-earthquake-embedded-target
    gameplay.spell-earthquake-phasing-target gameplay.spell-earthquake-mobile-target PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.spell-starlite-targets umoria_gameplay_tests spell-starlite-targets)
add_headless_test(gameplay.spell-fireball-vulnerability umoria_gameplay_tests spell-fireball-vulnerability)
add_headless_test(gameplay.spell-fireball-resistance-and-loot umoria_gameplay_tests spell-fireball-resistance-and-loot)
set_tests_properties(gameplay.spell-starlite-targets gameplay.spell-fireball-vulnerability gameplay.spell-fireball-resistance-and-loot
    PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.spell-stat-drain-sustains umoria_gameplay_tests spell-stat-drain-sustains)
add_headless_test(gameplay.spell-detect-evil-in-darkness umoria_gameplay_tests spell-detect-evil-in-darkness)
set_tests_properties(gameplay.spell-stat-drain-sustains gameplay.spell-detect-evil-in-darkness
    PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.spell-destroy-adjacent-chest-trap umoria_gameplay_tests spell-destroy-adjacent-chest-trap)
add_headless_test(gameplay.spell-confusion-resistance-and-duration umoria_gameplay_tests spell-confusion-resistance-and-duration)
add_headless_test(gameplay.spell-drain-life-targets umoria_gameplay_tests spell-drain-life-targets)
add_headless_test(gameplay.spell-fire-bolt-resistance umoria_gameplay_tests spell-fire-bolt-resistance)
set_tests_properties(
    gameplay.spell-confusion-resistance-and-duration
    gameplay.spell-drain-life-targets
    gameplay.spell-fire-bolt-resistance
    PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.spell-mass-polymorph-targets umoria_gameplay_tests spell-mass-polymorph-targets)
add_headless_test(gameplay.spell-clone-sleeping-target umoria_gameplay_tests spell-clone-sleeping-target)
add_headless_test(gameplay.spell-change-monster-hit-points umoria_gameplay_tests spell-change-monster-hit-points)
set_tests_properties(gameplay.spell-destroy-adjacent-chest-trap gameplay.spell-mass-polymorph-targets gameplay.spell-clone-sleeping-target gameplay.spell-change-monster-hit-points
    PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.spells-recharge-and-area umoria_gameplay_tests spells-recharge-and-area)
add_headless_test(gameplay.ui-inventory-wield-cursed-weapon umoria_gameplay_tests ui-inventory-wield-cursed-weapon)
add_headless_test(gameplay.ui-inventory-equip-stacked-torch umoria_gameplay_tests ui-inventory-equip-stacked-torch)
add_headless_test(gameplay.ui-inventory-swap-equipped-weapons umoria_gameplay_tests ui-inventory-swap-equipped-weapons)
add_headless_test(gameplay.ui-inventory-drop-last-equipped umoria_gameplay_tests ui-inventory-drop-last-equipped)
set_tests_properties(
    gameplay.ui-inventory-wield-cursed-weapon
    gameplay.ui-inventory-equip-stacked-torch
    gameplay.ui-inventory-swap-equipped-weapons
    gameplay.ui-inventory-drop-last-equipped
    PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.ui-inventory-ring-hand-confirm umoria_gameplay_tests ui-inventory-ring-hand-confirm)
add_headless_test(gameplay.ui-inventory-ring-hand-cancel umoria_gameplay_tests ui-inventory-ring-hand-cancel)
add_headless_test(gameplay.ui-inventory-ring-hand-left umoria_gameplay_tests ui-inventory-ring-hand-left)
add_headless_test(gameplay.ui-inventory-drop-by-inscription umoria_gameplay_tests ui-inventory-drop-by-inscription)
add_headless_test(gameplay.ui-inventory-switch-to-equipment-drop umoria_gameplay_tests ui-inventory-switch-to-equipment-drop)
set_tests_properties(gameplay.ui-inventory-ring-hand-confirm gameplay.ui-inventory-ring-hand-cancel gameplay.ui-inventory-ring-hand-left
    gameplay.ui-inventory-drop-by-inscription gameplay.ui-inventory-switch-to-equipment-drop PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.ui-inventory-interrupted-menu umoria_gameplay_tests ui-inventory-interrupted-menu)
set_tests_properties(
    gameplay.ui-inventory-interrupted-menu
    PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.ui-inventory-full-pack umoria_gameplay_tests ui-inventory-full-pack)
add_headless_test(gameplay.item-description-chests-and-charges umoria_gameplay_tests item-description-chests-and-charges)
add_headless_test(gameplay.throw-corpus-effects umoria_gameplay_tests throw-corpus-effects)
add_headless_test(gameplay.store-full-branches umoria_gameplay_tests store-full-branches)
add_headless_test(gameplay.monster-door-and-attacks-ext umoria_gameplay_tests monster-door-and-attacks-ext)
add_headless_test(gameplay.spells-and-menus-coverage umoria_gameplay_tests spells-and-menus-coverage)
add_headless_test(gameplay.ui-inventory-all-slots umoria_gameplay_tests ui-inventory-all-slots)
add_headless_test(gameplay.monster-attack-type-corpus umoria_gameplay_tests monster-attack-type-corpus)
add_headless_test(gameplay.monster-spell-corpus umoria_gameplay_tests monster-spell-corpus)
add_headless_test(gameplay.spells-potions-and-scrolls-ext umoria_gameplay_tests spells-potions-and-scrolls-ext)
add_headless_test(gameplay.wands-and-staves-corpus umoria_gameplay_tests wands-and-staves-corpus)
add_headless_test(gameplay.caster-levelup umoria_gameplay_tests caster-levelup)
add_headless_test(gameplay.spells-corpus-extra umoria_gameplay_tests spells-corpus-extra)
add_headless_test(gameplay.wand-mud-and-disarm umoria_gameplay_tests wand-mud-and-disarm)
add_headless_test(gameplay.store-final-offer-accept umoria_gameplay_tests store-final-offer-accept)
add_headless_test(gameplay.store-buy-final-retry umoria_gameplay_tests store-buy-final-retry)
add_headless_test(gameplay.store-buy-final-rejected umoria_gameplay_tests store-buy-final-rejected)
add_headless_test(gameplay.store-buy-final-kicked umoria_gameplay_tests store-buy-final-kicked)
add_headless_test(gameplay.store-sell-final-rejected umoria_gameplay_tests store-sell-final-rejected)
add_headless_test(gameplay.store-sell-final-kicked umoria_gameplay_tests store-sell-final-kicked)
add_headless_test(gameplay.store-sell-final-retry umoria_gameplay_tests store-sell-final-retry)
set_tests_properties(
    gameplay.store-buy-final-retry
    gameplay.store-buy-final-rejected
    gameplay.store-buy-final-kicked
    gameplay.store-sell-final-rejected
    gameplay.store-sell-final-kicked
    gameplay.store-sell-final-retry
    PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.store-sell-final-relative umoria_gameplay_tests store-sell-final-relative)
add_headless_test(gameplay.store-sell-final-repeat umoria_gameplay_tests store-sell-final-repeat)
add_headless_test(gameplay.store-sell-final-reputation umoria_gameplay_tests store-sell-final-reputation)
set_tests_properties(gameplay.store-sell-final-relative gameplay.store-sell-final-repeat gameplay.store-sell-final-reputation
    PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.store-sell-caps umoria_gameplay_tests store-sell-caps)
add_headless_test(gameplay.store-all-shops-sell umoria_gameplay_tests store-all-shops-sell)
add_headless_test(gameplay.store-item-value-branches umoria_gameplay_tests store-item-value-branches)
set_tests_properties(gameplay.store-item-value-branches PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.store-purchase-second-page umoria_gameplay_tests store-purchase-second-page)
set_tests_properties(gameplay.store-purchase-second-page PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.store-sell-rejected-by-shops umoria_gameplay_tests store-sell-rejected-by-shops)
add_headless_test(gameplay.store-sell-haggle-counteroffer umoria_gameplay_tests store-sell-haggle-counteroffer)
add_headless_test(gameplay.store-sell-insult-kick umoria_gameplay_tests store-sell-insult-kick)
add_headless_test(gameplay.store-purchase-haggle-clamp umoria_gameplay_tests store-purchase-haggle-clamp)
add_headless_test(gameplay.store-purchase-price-clamps umoria_gameplay_tests store-purchase-price-clamps)
add_headless_test(gameplay.store-sell-adjustment-clamps umoria_gameplay_tests store-sell-adjustment-clamps)
add_headless_test(gameplay.ui-inventory-picker-flip-erase-equipment umoria_gameplay_tests ui-inventory-picker-flip-erase-equipment)
add_headless_test(gameplay.ui-inventory-picker-equipment-gap umoria_gameplay_tests ui-inventory-picker-equipment-gap)
add_headless_test(gameplay.combat-arrow-consume umoria_gameplay_tests combat-arrow-consume)
add_headless_test(gameplay.combat-negative-damage umoria_gameplay_tests combat-negative-damage)
add_headless_test(gameplay.combat-confuse-immune umoria_gameplay_tests combat-confuse-immune)
add_headless_test(gameplay.combat-confuse-extend umoria_gameplay_tests combat-confuse-extend)
set_tests_properties(
    gameplay.store-sell-rejected-by-shops gameplay.store-sell-haggle-counteroffer gameplay.store-sell-insult-kick gameplay.store-purchase-haggle-clamp
    gameplay.store-purchase-price-clamps gameplay.store-sell-adjustment-clamps gameplay.ui-inventory-picker-flip-erase-equipment
    gameplay.ui-inventory-picker-equipment-gap gameplay.combat-arrow-consume gameplay.combat-negative-damage gameplay.combat-confuse-immune
    gameplay.combat-confuse-extend PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.monster-attack-sustained-effects umoria_gameplay_tests monster-attack-sustained-effects)
add_headless_test(gameplay.monster-attack-paralysis-outcomes umoria_gameplay_tests monster-attack-paralysis-outcomes)
add_headless_test(gameplay.monster-attack-steal-all-gold umoria_gameplay_tests monster-attack-steal-all-gold)
add_headless_test(gameplay.monster-attack-disenchant umoria_gameplay_tests monster-attack-disenchant)
add_headless_test(gameplay.monster-confusing-hands-extend umoria_gameplay_tests monster-confusing-hands-extend)
add_headless_test(gameplay.monster-confusing-hands-recall umoria_gameplay_tests monster-confusing-hands-recall)
add_headless_test(gameplay.monster-four-attacks umoria_gameplay_tests monster-four-attacks)
add_headless_test(gameplay.monster-kills-player-recall umoria_gameplay_tests monster-kills-player-recall)
add_headless_test(gameplay.monster-spell-kills-player-recall umoria_gameplay_tests monster-spell-kills-player-recall)
add_headless_test(gameplay.monster-resting-single-attack umoria_gameplay_tests monster-resting-single-attack)
add_headless_test(gameplay.monster-only-magic-recall umoria_gameplay_tests monster-only-magic-recall)
add_headless_test(gameplay.monster-aggravate-wake umoria_gameplay_tests monster-aggravate-wake)
add_headless_test(gameplay.monster-stun-instant-recover umoria_gameplay_tests monster-stun-instant-recover)
add_headless_test(gameplay.monster-dead-record-skip umoria_gameplay_tests monster-dead-record-skip)
add_headless_test(gameplay.monster-death-object-drop umoria_gameplay_tests monster-death-object-drop)
add_headless_test(gameplay.spell-sleep-lit-immune umoria_gameplay_tests spell-sleep-lit-immune)
add_headless_test(gameplay.spell-polymorph-winning-unaffected umoria_gameplay_tests spell-polymorph-winning-unaffected)
add_headless_test(gameplay.spell-speed-all-winning-unaffected umoria_gameplay_tests spell-speed-all-winning-unaffected)
add_headless_test(gameplay.spell-genocide-cancel-and-winning umoria_gameplay_tests spell-genocide-cancel-and-winning)
add_headless_test(gameplay.spell-dispel-undead-dissolves umoria_gameplay_tests spell-dispel-undead-dissolves)
add_headless_test(gameplay.spell-turn-undead-unaffected umoria_gameplay_tests spell-turn-undead-unaffected)
add_headless_test(gameplay.spell-slow-poison-floor umoria_gameplay_tests spell-slow-poison-floor)
add_headless_test(gameplay.spell-destroy-area-object umoria_gameplay_tests spell-destroy-area-object)
add_headless_test(gameplay.spell-surround-doors-replaces-object umoria_gameplay_tests spell-surround-doors-replaces-object)
add_headless_test(gameplay.spell-enchant-item-reroll umoria_gameplay_tests spell-enchant-item-reroll)
add_headless_test(gameplay.spell-lose-exp-levels umoria_gameplay_tests spell-lose-exp-levels)
add_headless_test(gameplay.spell-map-area-door-mark umoria_gameplay_tests spell-map-area-door-mark)
add_headless_test(gameplay.spell-fireball-range-and-treasure-recall umoria_gameplay_tests spell-fireball-range-and-treasure-recall)
add_headless_test(gameplay.spell-fireball-minimum-player-damage umoria_gameplay_tests spell-fireball-minimum-player-damage)
add_headless_test(gameplay.spell-teleport-player-widening umoria_gameplay_tests spell-teleport-player-widening)
add_headless_test(gameplay.monster-cast-after-death umoria_gameplay_tests monster-cast-after-death)
add_headless_test(gameplay.monster-dies-in-wall umoria_gameplay_tests monster-dies-in-wall)
add_headless_test(gameplay.monster-boundary-wall-block umoria_gameplay_tests monster-boundary-wall-block)
add_headless_test(gameplay.monster-cast-unknown-spell umoria_gameplay_tests monster-cast-unknown-spell)
add_headless_test(gameplay.monster-multiply-at-capacity umoria_gameplay_tests monster-multiply-at-capacity)
add_headless_test(gameplay.spell-breath-treasure-recall umoria_gameplay_tests spell-breath-treasure-recall)
add_headless_test(gameplay.spell-wall-to-mud-range umoria_gameplay_tests spell-wall-to-mud-range)
add_headless_test(gameplay.look-centre-second-ray umoria_gameplay_tests look-centre-second-ray)
add_headless_test(gameplay.look-opaque-window-find umoria_gameplay_tests look-opaque-window-find)
add_headless_test(gameplay.store-sell-haggle-exact-counter umoria_gameplay_tests store-sell-haggle-exact-counter)
set_tests_properties(
    gameplay.look-centre-second-ray gameplay.look-opaque-window-find gameplay.store-sell-haggle-exact-counter PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.look-sweep umoria_gameplay_tests look-sweep)
add_headless_test(gameplay.dungeon-allocate-unknown-type umoria_gameplay_tests dungeon-allocate-unknown-type)
set_tests_properties(
    gameplay.monster-cast-after-death gameplay.monster-dies-in-wall gameplay.monster-boundary-wall-block gameplay.monster-cast-unknown-spell
    gameplay.monster-multiply-at-capacity gameplay.spell-breath-treasure-recall
    gameplay.spell-wall-to-mud-range gameplay.dungeon-allocate-unknown-type gameplay.look-sweep PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.dungeon-tile-symbols umoria_gameplay_tests dungeon-tile-symbols)
add_headless_test(gameplay.score-open-failure umoria_gameplay_tests score-open-failure)
add_headless_test(gameplay.movement-light-door-and-run umoria_gameplay_tests movement-light-door-and-run)
set_tests_properties(
    gameplay.monster-attack-sustained-effects gameplay.monster-attack-paralysis-outcomes gameplay.monster-attack-steal-all-gold gameplay.monster-attack-disenchant
    gameplay.monster-confusing-hands-extend gameplay.monster-confusing-hands-recall gameplay.monster-four-attacks gameplay.monster-kills-player-recall
    gameplay.monster-spell-kills-player-recall gameplay.monster-resting-single-attack gameplay.monster-only-magic-recall gameplay.monster-aggravate-wake
    gameplay.monster-stun-instant-recover gameplay.monster-dead-record-skip gameplay.monster-death-object-drop gameplay.spell-sleep-lit-immune
    gameplay.spell-polymorph-winning-unaffected gameplay.spell-speed-all-winning-unaffected gameplay.spell-genocide-cancel-and-winning
    gameplay.spell-dispel-undead-dissolves gameplay.spell-turn-undead-unaffected gameplay.spell-slow-poison-floor gameplay.spell-destroy-area-object
    gameplay.spell-surround-doors-replaces-object gameplay.spell-enchant-item-reroll gameplay.spell-lose-exp-levels gameplay.spell-map-area-door-mark
    gameplay.spell-fireball-range-and-treasure-recall gameplay.spell-fireball-minimum-player-damage gameplay.spell-teleport-player-widening
    gameplay.dungeon-tile-symbols gameplay.score-open-failure gameplay.movement-light-door-and-run PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.ui-inventory-select-across-menus umoria_gameplay_tests ui-inventory-select-across-menus)
set_tests_properties(gameplay.ui-inventory-select-across-menus PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.ui-inventory-picker-input umoria_gameplay_tests ui-inventory-picker-input)
set_tests_properties(gameplay.ui-inventory-picker-input PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.ui-inventory-flip-empty umoria_gameplay_tests ui-inventory-flip-empty)
add_headless_test(gameplay.throw-crossbows umoria_gameplay_tests throw-crossbows)
add_headless_test(gameplay.throw-missile-facts-edges umoria_gameplay_tests throw-missile-facts-edges)
add_headless_test(gameplay.book-extra-spells umoria_gameplay_tests book-extra-spells)
add_headless_test(gameplay.priest-all-books umoria_gameplay_tests priest-all-books)
add_headless_test(gameplay.monster-door-bash-ext umoria_gameplay_tests monster-door-bash-ext)
set_tests_properties(gameplay.store-command-branches gameplay.store-sell-full gameplay.store-sell-undesirable gameplay.store-sell-cancel gameplay.store-sell-ration-insult gameplay.store-purchase-pack-full gameplay.recall-display gameplay.recall-memory-branches gameplay.cast-mage-book-1 gameplay.cast-mage-book-2 gameplay.cast-mage-book-3 gameplay.cast-mage-book-4 gameplay.monster-ai-and-attacks gameplay.ui-inventory-commands gameplay.throw-missiles-and-oil gameplay.item-description-corpus-ext gameplay.store-haggle-cycles gameplay.ui-inventory-edges gameplay.throw-missiles-ext gameplay.monster-spells-and-movement gameplay.store-auto-haggle-and-offers gameplay.monster-special-behaviors gameplay.spells-and-prayers-ext gameplay.spells-elements-and-detect gameplay.monster-chasing-and-win gameplay.ui-inventory-submenus gameplay.identify-dungeon-symbols gameplay.store-maintenance-and-bargain gameplay.wand-corpus-effects gameplay.store-haggle-complete gameplay.store-haggle-large-offer gameplay.monster-all-attack-effects gameplay.spells-recharge-and-area gameplay.ui-inventory-full-pack gameplay.item-description-chests-and-charges gameplay.throw-corpus-effects gameplay.store-full-branches gameplay.monster-door-and-attacks-ext gameplay.spells-and-menus-coverage gameplay.ui-inventory-all-slots gameplay.monster-attack-type-corpus gameplay.monster-spell-corpus gameplay.spells-potions-and-scrolls-ext gameplay.wands-and-staves-corpus gameplay.caster-levelup gameplay.spells-corpus-extra gameplay.wand-mud-and-disarm gameplay.store-final-offer-accept gameplay.store-sell-caps gameplay.store-all-shops-sell gameplay.ui-inventory-flip-empty gameplay.throw-crossbows gameplay.throw-missile-facts-edges gameplay.book-extra-spells gameplay.priest-all-books gameplay.monster-door-bash-ext PROPERTIES LABELS "headless;gameplay")
add_headless_test(gameplay.game-store-maintenance-boundary umoria_gameplay_tests game-store-maintenance-boundary)
add_headless_test(gameplay.game-start-eof-save umoria_gameplay_tests game-start-eof-save)
add_headless_test(gameplay.game-start-eof-save-failure umoria_gameplay_tests game-start-eof-save-failure)
add_headless_test(gameplay.game-start-wizard-decline umoria_gameplay_tests game-start-wizard-decline)
add_headless_test(gameplay.game-start-dead-save umoria_gameplay_tests game-start-dead-save)
add_headless_test(gameplay.game-regeneration-overflow umoria_gameplay_tests game-regeneration-overflow)
add_headless_test(gameplay.game-start-level-transition umoria_gameplay_tests game-start-level-transition)
set_tests_properties(gameplay.game-store-maintenance-boundary gameplay.game-start-eof-save gameplay.game-start-eof-save-failure gameplay.game-start-wizard-decline gameplay.game-start-dead-save gameplay.game-regeneration-overflow gameplay.game-start-level-transition PROPERTIES LABELS "headless;gameplay")
foreach (scenario turn-action color monochrome prompts timeouts input-exhaustion memory-terminal-edges game-driver-edges inventory-render equipment-render inventory-selection equipment-selection inventory-drop inventory-drop-stack-all inventory-drop-stack-one
        equipment-takeoff equipment-takeoff-cursed equipment-unwield equipment-unwield-cursed equipment-unwield-empty death-tomb death-winner death-winner-female death-record-file death-record-screen death-record-inventory death-save death-record-retry look-blind look-image look-empty
        treasure-magic-counters inventory-long-descriptions inventory-ring-left-empty inventory-ring-hand-right inventory-drop-stack-abort equipment-replace-cursed-head inventory-uppercase-weights-header inventory-takeoff-from-inventory-screen inventory-flip-equipment-and-drop inventory-drop-uppercase-decline inventory-takeoff-uppercase-decline inventory-wear-resume-empty-header inventory-equipment-resume-empty-header inventory-wear-stack-pack-full
        look-object look-monster look-unlit-monster search-toggle map-blind map-no-light map-locate-cancel heroism-timers quit-cancel quit-confirmed previous-message free-actions menus status-once turn-status-expiration turn-rest-expiration turn-light-ignition word-recall-up word-recall-down interrupt step-budget level-change level-change-down stairs-invalid-up stairs-invalid-down exit empty-save truncated-header incompatible-save)
    add_headless_test(headless.${scenario} umoria_headless_tests ${scenario})
endforeach ()
add_test(NAME headless.unknown-scenario COMMAND "${CMAKE_COMMAND}"
    "-DPROGRAM=$<TARGET_FILE:umoria_headless_tests>" "-DSCENARIO=unknown-scenario" "-DNAME=headless.unknown-scenario"
    "-DEXPECT=Unknown headless scenario: unknown-scenario" "-DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    "-DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/work" -P "${CMAKE_CURRENT_SOURCE_DIR}/support/run_expected_failure.cmake")
set_tests_properties(headless.unknown-scenario PROPERTIES LABELS "headless" TIMEOUT 10)

add_executable(umoria_builder_tests headless/builder_tests.cpp support/fixed_clock.cpp)
target_link_libraries(umoria_builder_tests PRIVATE umoria_test_support)
target_compile_options(umoria_builder_tests PRIVATE ${UMORIA_TEST_WARNING_FLAGS})
set_target_properties(umoria_builder_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
foreach (scenario entities bounds collisions inventory-capacity weight-capacity setup-phase dangling-reference field-catalog)
    add_headless_test(builder.${scenario} umoria_builder_tests ${scenario})
    set_tests_properties(builder.${scenario} PROPERTIES LABELS "headless;builder")
endforeach ()
add_test(NAME builder.unknown-scenario COMMAND "${CMAKE_COMMAND}"
    "-DPROGRAM=$<TARGET_FILE:umoria_builder_tests>" "-DSCENARIO=unknown-scenario" "-DNAME=builder.unknown-scenario"
    "-DEXPECT=Unknown builder scenario: unknown-scenario" "-DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    "-DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/work" -P "${CMAKE_CURRENT_SOURCE_DIR}/support/run_expected_failure.cmake")
set_tests_properties(builder.unknown-scenario PROPERTIES LABELS "headless;builder" TIMEOUT 10)

add_executable(umoria_invariant_tests headless/invariant_tests.cpp support/fixed_clock.cpp)
target_link_libraries(umoria_invariant_tests PRIVATE umoria_test_support)
target_compile_options(umoria_invariant_tests PRIVATE ${UMORIA_TEST_WARNING_FLAGS})
set_target_properties(umoria_invariant_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
foreach (scenario valid inventory-weight player-reference object-reference monster-reference inventory-gap equipment-weight phasing-monster)
    add_headless_test(invariant.${scenario} umoria_invariant_tests ${scenario})
    set_tests_properties(invariant.${scenario} PROPERTIES LABELS "headless;invariant")
endforeach ()
add_test(NAME invariant.unknown-scenario COMMAND "${CMAKE_COMMAND}"
    "-DPROGRAM=$<TARGET_FILE:umoria_invariant_tests>" "-DSCENARIO=unknown-scenario" "-DNAME=invariant.unknown-scenario"
    "-DEXPECT=Unknown invariant test: unknown-scenario" "-DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    "-DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/work" -P "${CMAKE_CURRENT_SOURCE_DIR}/support/run_expected_failure.cmake")
set_tests_properties(invariant.unknown-scenario PROPERTIES LABELS "headless;invariant" TIMEOUT 10)

add_executable(umoria_generation_tests generation/dungeon_generation_tests.cpp support/fixed_clock.cpp)
target_link_libraries(umoria_generation_tests PRIVATE umoria_test_support)
target_compile_options(umoria_generation_tests PRIVATE ${UMORIA_TEST_WARNING_FLAGS})
set_target_properties(umoria_generation_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
foreach (scenario seed-1-level-1 seed-42-level-1 seed-2026-level-10 seed-12345-level-25 seed-98765-level-40 seed-corpus branch-corpus town-day-night golden-hashes)
    add_headless_test(generation.${scenario} umoria_generation_tests ${scenario} "-DTIMEOUT=55")
    set_tests_properties(generation.${scenario} PROPERTIES LABELS "headless;generation" TIMEOUT 60)
endforeach ()

add_executable(umoria_soak_tests soak/soak_tests.cpp support/fixed_clock.cpp)
target_link_libraries(umoria_soak_tests PRIVATE umoria_test_support)
target_compile_options(umoria_soak_tests PRIVATE ${UMORIA_TEST_WARNING_FLAGS})
set_target_properties(umoria_soak_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
foreach (scenario warrior-1500 mage-1500 priest-1500 rogue-1500 stair-circuit)
    add_headless_test(soak.${scenario} umoria_soak_tests ${scenario} "-DTIMEOUT=55")
    set_tests_properties(soak.${scenario} PROPERTIES LABELS "headless;soak" TIMEOUT 60)
endforeach ()

add_executable(umoria_scenario_runner headless/scenario_runner.cpp support/fixed_clock.cpp)
target_link_libraries(umoria_scenario_runner PRIVATE umoria_test_support)
target_compile_options(umoria_scenario_runner PRIVATE ${UMORIA_TEST_WARNING_FLAGS})
set_target_properties(umoria_scenario_runner PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
foreach (scenario run-corridor interrupt)
    add_headless_test(scenario.${scenario} umoria_scenario_runner unused "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/scenarios/${scenario}.txt")
endforeach ()

add_headless_test(scenario.diagnostics umoria_scenario_runner unused
    "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/scenarios/diagnostics.txt" "-DEXPECT_FAILURE=ON")

# Python runs the Unix PTY layer and the portable declarative tooling.
option(UMORIA_PTY_TESTS "Build and register Unix PTY tests" ${UNIX})
set(python_requirement QUIET)
if (UNIX AND UMORIA_PTY_TESTS)
    set(python_requirement REQUIRED)
endif ()
if (CMAKE_VERSION VERSION_LESS "3.12")
    find_package(PythonInterp 3.9 ${python_requirement})
else ()
    find_package(Python3 3.9 ${python_requirement} COMPONENTS Interpreter)
    set(PYTHON_EXECUTABLE "${Python3_EXECUTABLE}")
endif ()
if (PYTHON_EXECUTABLE)
    add_test(NAME generated.fixed-corpus COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/generate_scenarios.py" --build-dir "${CMAKE_BINARY_DIR}" --seed 42 --cases 15 --timeout 5)
    add_test(NAME generated.validation COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/test_generated_scenarios.py" --build-dir "${CMAKE_BINARY_DIR}")
    set_tests_properties(generated.fixed-corpus generated.validation PROPERTIES LABELS "headless;generated" TIMEOUT 60)
    foreach (scenario healing-potion open-door world-state)
        add_test(NAME declarative.${scenario} COMMAND "${PYTHON_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/run_scenario.py" --build-dir "${CMAKE_BINARY_DIR}"
            --scenario "${CMAKE_CURRENT_SOURCE_DIR}/scenarios/${scenario}.json")
        set_tests_properties(declarative.${scenario} PROPERTIES LABELS "headless;declarative" TIMEOUT 25)
    endforeach ()
    add_test(NAME declarative.validation COMMAND "${PYTHON_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_declarative_scenarios.py"
        --build-dir "${CMAKE_BINARY_DIR}")
    set_tests_properties(declarative.validation PROPERTIES LABELS "headless;declarative" TIMEOUT 60)
    add_test(NAME meta.test-registration COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/check_test_registration.py")
    set_tests_properties(meta.test-registration PROPERTIES LABELS "meta" TIMEOUT 10)
endif ()

# PTY facilities are Unix-specific. Portable logic tests still run on Windows.
if (UNIX AND UMORIA_PTY_TESTS)
    foreach (suite terminal)
        add_executable(umoria_${suite}_tests ${suite}/${suite}_tests.cpp)
        target_link_libraries(umoria_${suite}_tests PRIVATE umoria_core)
        target_include_directories(umoria_${suite}_tests PRIVATE support)
        target_compile_options(umoria_${suite}_tests PRIVATE ${UMORIA_TEST_WARNING_FLAGS})
        set_target_properties(umoria_${suite}_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    endforeach ()
    function(add_terminal_test name target scenario)
        add_test(NAME ${name} COMMAND "${PYTHON_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
            --resources "${CMAKE_BINARY_DIR}/umoria"
            --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
            --expect "PASS ${scenario}" ${ARGN} -- "$<TARGET_FILE:${target}>" ${scenario})
        set_tests_properties(${name} PROPERTIES LABELS "terminal" TIMEOUT 25)
    endfunction()
    foreach (scenario color input split-input backend-operations)
        if (scenario STREQUAL "split-input")
            add_terminal_test(terminal.${scenario} umoria_terminal_tests ${scenario} --split-input)
        elseif (scenario STREQUAL "backend-operations")
            add_terminal_test(terminal.${scenario} umoria_terminal_tests ${scenario} --interrupt-input)
        else ()
            add_terminal_test(terminal.${scenario} umoria_terminal_tests ${scenario})
        endif ()
    endforeach ()
    add_test(NAME terminal.small-screen COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --rows 20 --expect "Screen too small for moria." --exit-code 1 -- "$<TARGET_FILE:umoria_terminal_tests>" color)
    set_tests_properties(terminal.small-screen PROPERTIES LABELS "terminal" TIMEOUT 25)
    add_test(NAME terminal.narrow-screen COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --columns 79 --expect "Screen too small for moria." --exit-code 1 -- "$<TARGET_FILE:umoria_terminal_tests>" color)
    set_tests_properties(terminal.narrow-screen PROPERTIES LABELS "terminal" TIMEOUT 25)
    foreach (scenario backend-fail-move backend-fail-put backend-fail-text backend-fail-unread-overflow)
        add_test(NAME terminal.${scenario} COMMAND "${PYTHON_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
            --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
            --expect EXPECTED_ABORT -- "$<TARGET_FILE:umoria_terminal_tests>" ${scenario})
        set_tests_properties(terminal.${scenario} PROPERTIES LABELS "terminal" TIMEOUT 25)
    endforeach ()
    foreach (scenario empty-save truncated-header incompatible-save)
        add_test(NAME terminal.${scenario} COMMAND "${PYTHON_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
            --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
            --expect "Please try again without that save file." --forbid "PASS ${scenario}" -- "$<TARGET_FILE:umoria_terminal_tests>" ${scenario})
        set_tests_properties(terminal.${scenario} PROPERTIES LABELS "terminal" TIMEOUT 25)
    endforeach ()
    add_test(NAME terminal.unknown-scenario COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --exit-code 1 --expect "Unknown terminal scenario: unknown-scenario" -- "$<TARGET_FILE:umoria_terminal_tests>" unknown-scenario)
    set_tests_properties(terminal.unknown-scenario PROPERTIES LABELS "terminal" TIMEOUT 25)
    add_terminal_test(terminal.monochrome umoria_terminal_tests monochrome --term vt100)
    add_test(NAME cli.version COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --expect "${umoria_version}" -- "$<TARGET_FILE:umoria>" -v)
    add_test(NAME cli.help COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --expect "Usage:" -- "$<TARGET_FILE:umoria>" -h)
    add_test(NAME cli.options COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --expect "${umoria_version}" -- "$<TARGET_FILE:umoria>" -n -r -w -s 42 -v)
    add_test(NAME cli.seed-omitted COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --send-on "press any key to continue ]" " "
        --send-on "Choose a race" a --send-on "m) Male" m
        --send-on "to accept characteristics" [[\x1b]] --send-on "a) Warrior" a
        --send-on "Enter your player's name" [[Seed Check\n]]
        --send-on "press any key to continue, or Q" Q
        --forbid "Game seed must be a decimal number" -- "$<TARGET_FILE:umoria>" -s)
    add_test(NAME cli.seed-negative-number COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --exit-code 255 --expect "Game seed must be a decimal number" -- "$<TARGET_FILE:umoria>" -s -1)
    # The option and its argument must remain separate argv entries.
    add_test(NAME cli.invalid-seed COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --exit-code 255 --expect "Game seed must be a decimal number"
        -- "$<TARGET_FILE:umoria>" -s invalid)
    add_test(NAME cli.seed-out-of-range COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --exit-code 255 --expect "Game seed must be a decimal number" -- "$<TARGET_FILE:umoria>" -s 0)
    add_test(NAME cli.seed-overflow COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --exit-code 255 --expect "Game seed must be a decimal number"
        -- "$<TARGET_FILE:umoria>" -s 4294967297)
    add_test(NAME cli.small-terminal COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --rows 10 --columns 40 --exit-code 1 --expect "Screen too small for moria." -- "$<TARGET_FILE:umoria>")
    set_tests_properties(cli.small-terminal PROPERTIES LABELS "terminal;cli" TIMEOUT 25)
    add_test(NAME cli.score-open-failure COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --omit-score-file --exit-code 1 --expect "Can't open score file" -- "$<TARGET_FILE:umoria>" -v)
    add_test(NAME cli.scores COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --empty-score-file -- "$<TARGET_FILE:umoria>" -d)
    add_test(NAME terminal.staged-input COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/run_pty.py"
        --resources "${CMAKE_BINARY_DIR}/umoria" --fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        --send-on "MARK ONE" a --send-on "MARK TWO" b --expect "Both replies received"
        -- "${PYTHON_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/terminal/check_staged_input.py")
    set_tests_properties(terminal.staged-input PROPERTIES LABELS "terminal" TIMEOUT 10)
    add_test(NAME cli.lifecycle COMMAND "${PYTHON_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/terminal/cli_lifecycle.py" "$<TARGET_FILE:umoria>"
        --check-saves "$<TARGET_FILE:umoria_gameplay_tests>"
        --failure-dir "${CMAKE_CURRENT_BINARY_DIR}/work")
    set_tests_properties(cli.lifecycle PROPERTIES LABELS "terminal;cli" TIMEOUT 40)
    set_tests_properties(cli.version cli.help cli.options cli.seed-omitted cli.seed-negative-number cli.invalid-seed cli.seed-out-of-range cli.seed-overflow cli.score-open-failure cli.scores PROPERTIES LABELS "terminal;cli" TIMEOUT 25)
endif ()
