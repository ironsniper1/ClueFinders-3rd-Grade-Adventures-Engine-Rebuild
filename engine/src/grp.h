/* RGrp resource group archives (Assets\*.grp).
 * Layout (big-endian): "RGrp" u32 0 | u32 count | u32 dirOffset
 * dir entry (16 bytes): char[4] type | u32 id | u32 size | u32 offset (from the group's start)
 * An entry of type "RGrp" is a nested group (a resource group the scripts load with LoadResourceGroup). */
#ifndef CF3_GRP_H
#define CF3_GRP_H
#include <stdint.h>

typedef struct {
    uint32_t type;          /* four characters, big-endian, e.g. 'ASEQ' */
    uint32_t id;
    const uint8_t *data;
    uint32_t size;
    int file;               /* index of the .grp file */
    uint32_t group;         /* id of the nested RGrp holding it, 0 = top level */
} Res;

#define FOURCC(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))
#define T_ASEQ FOURCC('A', 'S', 'E', 'Q')
#define T_RRGB FOURCC('R', 'R', 'G', 'B')
#define T_WAVE FOURCC('W', 'A', 'V', 'E')
#define T_MPS  FOURCC('M', 'P', 'S', ' ')
#define T_SCIX FOURCC('S', 'c', 'I', 'x')

void grp_set_dir(const char *assets_dir);
/* Opens a group file by name (case-insensitive, e.g. "Signin.grp"); returns its index or -1. Opening twice is a no-op. */
int grp_open(const char *name);
void grp_close(int file);
/* Most recently opened files are searched first. group 0 = any group. */
const Res *grp_find(uint32_t type, uint32_t id);
const Res *grp_find_in(int file, uint32_t type, uint32_t id);
/* First resource of a type in a nested group (e.g. the palette of group 700). */
const Res *grp_first_in_group(uint32_t type, uint32_t group);
/* Some files hold the same ids in several nested groups (MMA3.grp: one group per level). While a group is preferred,
 * a lookup that matches in it wins over the same id elsewhere in that file. */
void grp_prefer(uint32_t group, int on);
const char *grp_file_name(int file);
int grp_count(void);

#endif
