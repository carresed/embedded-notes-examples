# DEBUG is defined in Debug builds only: the article's debug-freeze snippet is under #ifdef DEBUG.
# I_UNDERSTAND_THIS_IS_IRREVERSIBLE is never defined here (option-byte write, see README).
add_example(l4-iwdg-stop-freeze TARGET L476 SOURCES main.c DEFINES $<$<CONFIG:Debug>:DEBUG>)
