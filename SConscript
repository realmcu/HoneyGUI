# for module compiling
import os
from building import *


objs = []
cwd  = GetCurrentDir()

objs = objs + SConscript(cwd + '/realgui/SConscript')

# example/ is a submodule (HoneyGUI-examples). When it is not checked out this
# module tree simply carries no demos. The simulators are where a .config that
# selects a demo gets an error for it, since only they can see the selection.
example_sconscript = cwd + '/example/SConscript'
if os.path.exists(example_sconscript):
    objs += SConscript(example_sconscript)

Return('objs')
