function(nacar_apply_tail_calls target)
  target_compile_options(${target} PRIVATE $<$<CXX_COMPILER_ID:GNU>:-foptimize-sibling-calls>)
endfunction()
