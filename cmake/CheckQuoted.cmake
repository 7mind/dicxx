# Fails unless the file DOCUMENT contains the text of every file in QUOTED, verbatim.
#
#     cmake -DDOCUMENT=<file> "-DQUOTED=<file>;<file>" -P CheckQuoted.cmake
file(READ ${DOCUMENT} document)
foreach(quoted IN LISTS QUOTED)
    file(READ ${quoted} text)
    string(FIND "${document}" "${text}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "${DOCUMENT} does not quote ${quoted} as it is now")
    endif()
endforeach()
