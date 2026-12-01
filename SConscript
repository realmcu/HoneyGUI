# for module compiling
import os
from building import *


objs = []
cwd  = GetCurrentDir()

objs = objs + SConscript(cwd + '/realgui/SConscript')

# example/ is a submodule. Without it this tree is engine-only, with no demos.
example_sconscript = cwd + '/example/SConscript'
if os.path.exists(example_sconscript):
    objs += SConscript(example_sconscript)

Return('objs')
