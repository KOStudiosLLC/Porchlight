// made by click.py
enum { ClickRate = 32768, ClickLead = 1644, ClickCount = 6560 };
#ifdef PORCH_CLICK_SOUND            // boot.nds brings it (blob.c): the menu needs its room
__attribute__((aligned(4))) static const s16 clickSound[ClickCount] = {0};   // silent here: see README.md, the sounds
#endif
