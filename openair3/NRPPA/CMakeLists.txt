# SPDX-License-Identifier: LicenseRef-CSSL-1.0

add_subdirectory(MESSAGES)

add_library(nrppa
  nrppa_pos_assistance.c
  nrppa_assistance_control.c
  nrppa_common.c
  nrppa_gNB.c
  nrppa_gNB_config.c
  nrppa_gNB_handlers.c
  nrppa_gNB_decoder.c
  nrppa_gNB_ue_context.c
  nrppa_gNB_location_information_transfer.c
  nrppa_gNB_encoder.c
  nrppa_gNB_measurement_information_transfer.c
  )

target_link_libraries(nrppa PUBLIC asn1_nrppa)
target_link_libraries(nrppa PRIVATE asn1_lte_rrc_hdrs asn1_nr_rrc_hdrs log_headers)

if(ENABLE_TESTS)
  add_executable(test_nrppa_assistance_dispatch tests/test_nrppa_assistance_dispatch.c nrppa_gNB_handlers.c)
  target_link_libraries(test_nrppa_assistance_dispatch PRIVATE nrppa asn1_lte_rrc_hdrs asn1_nr_rrc_hdrs minimal_lib)
  add_dependencies(tests test_nrppa_assistance_dispatch)
  add_test(NAME test_nrppa_assistance_dispatch COMMAND test_nrppa_assistance_dispatch)
  add_executable(test_nrppa_assistance_control tests/test_nrppa_assistance_control.c)
  target_link_libraries(test_nrppa_assistance_control PRIVATE nrppa minimal_lib)
  add_dependencies(tests test_nrppa_assistance_control)
  add_test(NAME test_nrppa_assistance_control COMMAND test_nrppa_assistance_control)
  add_executable(test_nrppa_pos_assistance tests/test_nrppa_pos_assistance.c)
  target_link_libraries(test_nrppa_pos_assistance PRIVATE nrppa)
  add_dependencies(tests test_nrppa_pos_assistance)
  add_test(NAME test_nrppa_pos_assistance COMMAND test_nrppa_pos_assistance)
endif()
