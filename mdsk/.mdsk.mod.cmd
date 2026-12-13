savedcmd_mdsk.mod := printf '%s\n'   mdsk.o | awk '!x[$$0]++ { print("./"$$0) }' > mdsk.mod
