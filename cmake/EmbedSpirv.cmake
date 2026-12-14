file(READ "${INPUT}" code HEX)
string(REGEX REPLACE "(..)(..)(..)(..)" "0x\\4\\3\\2\\1u," words "${code}")
# Keep generated lines short for MSVC, including large fragment shaders.
string(REPEAT "0x........u," 8 row)
string(REGEX REPLACE "(${row})" "\\1\n" words "${words}")
file(WRITE "${OUTPUT}" "#pragma once\n#include <cstdint>\nnamespace runeal::spv {\ninline constexpr std::uint32_t ${NAME}[] = {\n${words}\n};\n}\n")
