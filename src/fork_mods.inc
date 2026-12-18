/* fork_mods.inc -- SuperSWOS's own mods (src/mods_builtin.c). */
extern const ModDef ModDef_livingcareer;    /* src/living_career.c */
extern const ModDef ModDef_superswos;       /* src/mod_superswos.c */
#define FORK_MOD_LIST MOD_SDL(ModDef_livingcareer) MOD_SDL(ModDef_superswos)
