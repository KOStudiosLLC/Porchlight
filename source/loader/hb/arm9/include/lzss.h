#ifndef LZ77_DECOMPRESS_H
#define LZ77_DECOMPRESS_H

#ifdef __cplusplus
extern "C" {
#endif
bool LZ77_Decompress(const u8* source, const u32 size, u8* destination);	// (size: of what is packed; false: it ends before the end)

#ifdef __cplusplus
}
#endif
#endif /* DECOMPRESS_H */
