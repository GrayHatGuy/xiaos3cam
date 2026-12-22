# PlatformIO pre-build script: keep the builder's home-folder path out of the firmware.
#
# Library code uses __FILE__ in error and assert messages, so every build embeds
# the absolute path of the framework sources, e.g.
#   C:/Users/<name>/.platformio/packages/framework-arduinoespressif32/...
# This maps the home folder to "~" in those strings. The compiled code is otherwise
# unchanged. Both slash styles are mapped because Windows paths reach the compiler
# either way.
Import("env")
import os

home = os.path.expanduser("~").rstrip("\\/")
flags = []
for p in sorted({home, home.replace("\\", "/")}):
    flags.append("-fmacro-prefix-map=%s=~" % p)
env.Append(CCFLAGS=flags)
