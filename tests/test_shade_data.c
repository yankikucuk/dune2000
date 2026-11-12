/* The shade tables the game uses come from the shipped cache PALETTE.RES
   (0x453a87): loaded byte for byte; the rebuilt tables (spec 4.4 formulas)
   are reported for reference. Runs only with DUNE2000_DATA set. */
#include "data/file_bytes.h"
#include "data/palette.h"
#include "render/shade.h"
#include "test_support.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RES_DARKEN 0x00000
#define RES_LIGHTEN 0x02000
#define RES_BLEND 0x04000
#define RES_ADDITIVE 0x14000
#define RES_HALF 0x24000
#define RES_SIZE 0x24100

static int count_differences(const uint8_t *expected, const uint8_t *actual, size_t size)
{
    int differences = 0;
    for (size_t i = 0; i < size; i++) differences += expected[i] != actual[i];
    return differences;
}

int main(void)
{
    const char *directory = getenv("DUNE2000_DATA");
    if (directory == NULL) return 77;
    char path[1200];
    file_path_join(path, sizeof path, directory, "bin/PALETTE.BIN");
    Palette palette;
    EXPECT(palette_load_file(path, &palette));
    file_path_join(path, sizeof path, directory, "PALETTE.RES");
    FileBytes res;
    EXPECT(file_bytes_read(path, &res) && res.size == RES_SIZE);
    ShadeTables *tables = calloc(1, sizeof *tables);
    shade_tables_build(tables, &palette);
    file_path_join(path, sizeof path, directory, "PALETTE.RES");
    ShadeTables *rebuilt = calloc(1, sizeof *rebuilt);
    *rebuilt = *tables;
    EXPECT(shade_tables_load_cache(tables, path));
    int darken = count_differences(res.bytes + RES_DARKEN, &tables->darken[0][0], 32 * 256);
    int lighten = count_differences(res.bytes + RES_LIGHTEN, &tables->lighten[0][0], 32 * 256);
    int blend = count_differences(res.bytes + RES_BLEND, &tables->blend[0][0], 256 * 256);
    int additive = count_differences(res.bytes + RES_ADDITIVE, &tables->additive[0][0], 256 * 256);
    int half = count_differences(res.bytes + RES_HALF, tables->half, 256);
    printf("PALETTE.RES differences: darken %d, lighten %d, blend %d, additive %d, half %d\n", darken, lighten, blend, additive, half);
    EXPECT(darken == 0 && lighten == 0 && blend == 0 && additive == 0 && half == 0);
    printf("rebuilt from PALETTE.BIN: darken %d, blend %d differ\n", count_differences(res.bytes, &rebuilt->darken[0][0], 32 * 256),
           count_differences(res.bytes + RES_BLEND, &rebuilt->blend[0][0], 256 * 256));
    free(rebuilt);
    file_bytes_free(&res);
    free(tables);
    return 0;
}
