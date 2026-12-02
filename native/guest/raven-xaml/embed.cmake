# Writes OUTPUT, a C header holding INPUT's bytes as NAME, with NAME_size its length: the theme resources raven-xaml carries.
file(READ "${INPUT}" HEX HEX)
string(LENGTH "${HEX}" DIGITS)
math(EXPR SIZE "${DIGITS} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," BYTES "${HEX}")
string(REGEX REPLACE "((0x..,){32})" "\\1\n\t" BYTES "${BYTES}")
file(WRITE "${OUTPUT}" "/* Generated from ${INPUT} by embed.cmake: do not edit. */\nstatic const unsigned char ${NAME}[] = {\n\t${BYTES}\n};\nstatic const unsigned int ${NAME}_size = ${SIZE};\n")
