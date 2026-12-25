# NULL JSFX - a portable REAPER folder for the portable_drum_kit test (4.8): the compare host
# copied into a folder with a reaper.ini beside it and a Data/null_jsfx_kits of the test kit, as
# a portable REAPER lays it out. Run with -DEXE=<compare> -DDIR=<folder> -DKITS=<null_jsfx_kits>.
file(REMOVE_RECURSE "${DIR}")
file(MAKE_DIRECTORY "${DIR}/Data")
file(COPY "${EXE}" DESTINATION "${DIR}")
file(WRITE "${DIR}/reaper.ini" "[REAPER]\n")
file(COPY "${KITS}" DESTINATION "${DIR}/Data")
