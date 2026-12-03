# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

# Reports an optional dependency that is wanted but was not found, and so a feature that is switched
# off. A local build only gets a warning and still works. With FLUVEL_REQUIRE_OPTIONAL_DEPENDENCIES
# ON (the CI and the releases), the configuration fails instead, so that a missing dependency is
# not hidden behind a green build.
function(fluvel_optional_missing message_text)
    if(FLUVEL_REQUIRE_OPTIONAL_DEPENDENCIES)
        message(FATAL_ERROR
            "${message_text}\n"
            "FLUVEL_REQUIRE_OPTIONAL_DEPENDENCIES is ON: install the dependency or turn the "
            "corresponding FLUVEL_ENABLE_* option OFF.")
    else()
        message(WARNING "${message_text}")
    endif()
endfunction()
