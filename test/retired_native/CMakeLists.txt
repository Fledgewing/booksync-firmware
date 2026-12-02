add_test(NAME RetiredNativeBoundaryRegression
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_retired.py
    --cxx ${CMAKE_CXX_COMPILER})
