// The stdio of what is included next goes to the card of fat_cut.h.
#define fopen ff_fopen
#define fclose ff_fclose
#define fileno(f) (f)
#define ftruncate ff_truncate
#define stat(p, s) ff_stat(p, s)
#define remove ff_remove
#define rename ff_rename
#define FAT_getAttr ff_getAttr
#define FAT_setAttr ff_setAttr
