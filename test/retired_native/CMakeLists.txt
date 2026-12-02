add_test(NAME RetiredNativeBoundaryRegression
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_retired.py
    --cxx ${CMAKE_CXX_COMPILER})

if(NODE_EXECUTABLE)
  add_test(NAME RetiredPluginWebInitializerRegression
    COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_web_initializers.cjs)
endif()
