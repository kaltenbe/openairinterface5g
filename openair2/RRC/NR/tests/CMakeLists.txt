# SPDX-License-Identifier: LicenseRef-CSSL-1.0

add_executable(rrc_bearers_test rrc_bearers_test.c ../rrc_gNB_radio_bearers.c ${OPENAIR2_DIR}/LAYER2/nr_pdcp/asn1_utils.c)
add_dependencies(tests rrc_bearers_test)
add_test(NAME rrc_bearers_test COMMAND rrc_bearers_test)
target_include_directories(rrc_bearers_test PRIVATE ./common/utils/ds common/utils/LOG)
target_link_libraries(rrc_bearers_test PRIVATE ds alg asn1_e1ap asn1_lte_rrc_hdrs asn1_nr_rrc_hdrs LOG ${T_LIB})
target_compile_definitions(rrc_bearers_test PRIVATE ENABLE_TESTS)

add_executable(rrc_cell_management_test rrc_cell_management_test.c)
add_dependencies(tests rrc_cell_management_test)
add_test(NAME rrc_cell_management_test COMMAND rrc_cell_management_test)
target_include_directories(rrc_cell_management_test PRIVATE ./common/utils/ds common/utils/LOG)
target_link_libraries(rrc_cell_management_test PRIVATE
  rrc_cell_management
  f1ap
  ds
  alg
  LOG
  utils
  asn1_nr_rrc_hdrs
  asn1_lte_rrc_hdrs
)
target_compile_definitions(rrc_cell_management_test PRIVATE ENABLE_TESTS)

add_executable(test_rrc_possib test_rrc_possib.c)
target_link_libraries(test_rrc_possib PRIVATE nr_rrc_possib minimal_lib)
add_dependencies(tests test_rrc_possib)
add_test(NAME test_rrc_possib COMMAND test_rrc_possib)

add_executable(test_pos_assistance_transport test_pos_assistance_transport.c)
target_include_directories(test_pos_assistance_transport PRIVATE ${OPENAIR2_DIR}/F1AP)
target_compile_options(test_pos_assistance_transport PRIVATE -ffunction-sections -fdata-sections)
target_link_options(test_pos_assistance_transport PRIVATE -Wl,--gc-sections,--no-export-dynamic)
target_link_libraries(test_pos_assistance_transport PRIVATE f1ap_lib asn1_f1ap asn1_nr_rrc_hdrs asn1_lte_rrc_hdrs minimal_lib)
add_dependencies(tests test_pos_assistance_transport)
add_test(NAME test_pos_assistance_transport COMMAND test_pos_assistance_transport)

add_executable(test_assistance_routing test_assistance_routing.c ../rrc_gNB_NRPPA.c ${OPENAIR2_DIR}/F1AP/f1ap_common.c)
target_compile_options(test_assistance_routing PRIVATE -ffunction-sections -fdata-sections)
target_link_options(test_assistance_routing PRIVATE -Wl,--gc-sections,--no-export-dynamic)
target_link_libraries(test_assistance_routing PRIVATE asn1_nr_rrc asn1_nrppa f1ap_lib asn1_f1ap asn1_lte_rrc_hdrs minimal_lib ds)
add_dependencies(tests test_assistance_routing)
add_test(NAME test_assistance_routing COMMAND test_assistance_routing)
