/*
 * dspk5_pack.c — Fast C99 True-Color RGB666 + Alpha8 QOI Packer for DSPK v5
 * Supports:
 *   1) dspk5_pack <raw_in> <pak_out>          (from build_hd_sprites.py raw RGBA stream)
 *   2) dspk5_pack --repack8 <pak8_in> <pak_out> (fast 0.2s upgrade from 8-bit QOI DSPK)
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

static inline int wrap6(int x) {
    int u = x & 63;
    return (u >= 32) ? (u - 64) : u;
}

static size_t qoi6_encode_argb(const uint8_t *rgba, size_t pixel_count, uint8_t *out) {
    uint32_t index[64];
    memset(index, 0, sizeof(index));
    uint8_t pr = 0, pg = 0, pb = 0, pa = 0;
    uint32_t prev_px = 0;
    int run = 0;
    size_t op = 0;

    for (size_t i = 0; i < pixel_count; ++i) {
        uint8_t raw_a = rgba[i * 4 + 3];
        uint8_t a = (raw_a >= 248) ? 255u : ((raw_a < 8) ? 0u : (uint8_t)(raw_a & 0xFCu));
        uint8_t r = (a == 0) ? 0 : (uint8_t)(rgba[i * 4 + 0] >> 2);
        uint8_t g = (a == 0) ? 0 : (uint8_t)(rgba[i * 4 + 1] >> 2);
        uint8_t b = (a == 0) ? 0 : (uint8_t)(rgba[i * 4 + 2] >> 2);
        uint32_t px = ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;

        if (px == prev_px) {
            run++;
            if (run == 62 || i + 1 == pixel_count) {
                out[op++] = (uint8_t)(0xC0u | (uint32_t)(run - 1));
                run = 0;
            }
            continue;
        }
        if (run > 0) {
            out[op++] = (uint8_t)(0xC0u | (uint32_t)(run - 1));
            run = 0;
        }

        uint32_t h = ((uint32_t)r * 3u + (uint32_t)g * 5u + (uint32_t)b * 7u + (uint32_t)a * 11u) & 63u;
        if (index[h] == px) {
            out[op++] = (uint8_t)h;
        } else {
            index[h] = px;
            if (a == pa) {
                int dr = wrap6((int)r - (int)pr);
                int dg = wrap6((int)g - (int)pg);
                int db = wrap6((int)b - (int)pb);
                int dr_dg = wrap6(dr - dg);
                int db_dg = wrap6(db - dg);

                if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
                    out[op++] = (uint8_t)(0x40u | ((uint32_t)(dr + 2) << 4) |
                                          ((uint32_t)(dg + 2) << 2) | (uint32_t)(db + 2));
                } else if (dg >= -32 && dg <= 31 &&
                           dr_dg >= -8 && dr_dg <= 7 &&
                           db_dg >= -8 && db_dg <= 7) {
                    out[op++] = (uint8_t)(0x80u | (uint32_t)(dg + 32));
                    out[op++] = (uint8_t)(((uint32_t)(dr_dg + 8) << 4) | (uint32_t)(db_dg + 8));
                } else {
                    out[op++] = 0xFEu;
                    out[op++] = r;
                    out[op++] = g;
                    out[op++] = b;
                }
            } else {
                out[op++] = 0xFFu;
                out[op++] = r;
                out[op++] = g;
                out[op++] = b;
                out[op++] = a;
            }
        }
        prev_px = px;
        pr = r; pg = g; pb = b; pa = a;
    }
    return op;
}

static void qoi8_decode_to_rgba(const uint8_t *src, uint32_t src_len, uint8_t *rgba_out, size_t npix) {
    uint32_t index[64];
    memset(index, 0, sizeof(index));
    uint8_t pr = 0, pg = 0, pb = 0, pa = 0;
    uint32_t prev_px = 0;
    uint32_t si = 0;
    int run = 0;
    for (size_t di = 0; di < npix; ++di) {
        if (run > 0) {
            run--;
        } else if (si < src_len) {
            uint8_t b0 = src[si++];
            if (b0 == 0xFEu) {
                pr = src[si++]; pg = src[si++]; pb = src[si++];
                prev_px = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
                index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_px;
            } else if (b0 == 0xFFu) {
                pr = src[si++]; pg = src[si++]; pb = src[si++]; pa = src[si++];
                prev_px = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
                index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_px;
            } else if ((b0 & 0xC0u) == 0x00u) {
                prev_px = index[b0 & 63u];
                pa = (uint8_t)(prev_px >> 24); pr = (uint8_t)(prev_px >> 16);
                pg = (uint8_t)(prev_px >> 8);  pb = (uint8_t)(prev_px);
            } else if ((b0 & 0xC0u) == 0x40u) {
                pr = (uint8_t)(pr + ((int)((b0 >> 4) & 3u) - 2));
                pg = (uint8_t)(pg + ((int)((b0 >> 2) & 3u) - 2));
                pb = (uint8_t)(pb + ((int)(b0 & 3u) - 2));
                prev_px = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
                index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_px;
            } else if ((b0 & 0xC0u) == 0x80u) {
                uint8_t b1 = src[si++];
                int dg = (int)(b0 & 0x3Fu) - 32;
                pr = (uint8_t)(pr + dg - 8 + (int)((b1 >> 4) & 0x0Fu));
                pg = (uint8_t)(pg + dg);
                pb = (uint8_t)(pb + dg - 8 + (int)(b1 & 0x0Fu));
                prev_px = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
                index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_px;
            } else {
                run = (int)(b0 & 0x3Fu);
            }
        }
        rgba_out[di * 4 + 0] = pr;
        rgba_out[di * 4 + 1] = pg;
        rgba_out[di * 4 + 2] = pb;
        rgba_out[di * 4 + 3] = pa;
    }
}

static void qoi6_decode_to_rgba(const uint8_t *src, uint32_t src_len, uint8_t *rgba_out, size_t npix) {
    uint32_t index[64];
    memset(index, 0, sizeof(index));
    uint8_t pr = 0, pg = 0, pb = 0, pa = 0;
    uint32_t prev_px = 0;
    uint32_t si = 0;
    int run = 0;
    for (size_t di = 0; di < npix; ++di) {
        if (run > 0) {
            run--;
        } else if (si < src_len) {
            uint8_t b0 = src[si++];
            if (b0 == 0xFEu) {
                pr = src[si++]; pg = src[si++]; pb = src[si++];
                prev_px = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
                index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_px;
            } else if (b0 == 0xFFu) {
                pr = src[si++]; pg = src[si++]; pb = src[si++]; pa = src[si++];
                prev_px = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
                index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_px;
            } else if ((b0 & 0xC0u) == 0x00u) {
                prev_px = index[b0 & 63u];
                pa = (uint8_t)(prev_px >> 24); pr = (uint8_t)(prev_px >> 16);
                pg = (uint8_t)(prev_px >> 8);  pb = (uint8_t)(prev_px);
            } else if ((b0 & 0xC0u) == 0x40u) {
                pr = (uint8_t)((pr + ((int)((b0 >> 4) & 3u) - 2)) & 63);
                pg = (uint8_t)((pg + ((int)((b0 >> 2) & 3u) - 2)) & 63);
                pb = (uint8_t)((pb + ((int)(b0 & 3u) - 2)) & 63);
                prev_px = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
                index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_px;
            } else if ((b0 & 0xC0u) == 0x80u) {
                uint8_t b1 = src[si++];
                int dg = (int)(b0 & 0x3Fu) - 32;
                pr = (uint8_t)((pr + dg - 8 + (int)((b1 >> 4) & 0x0Fu)) & 63);
                pg = (uint8_t)((pg + dg) & 63);
                pb = (uint8_t)((pb + dg - 8 + (int)(b1 & 0x0Fu)) & 63);
                prev_px = ((uint32_t)pa << 24) | ((uint32_t)pr << 16) | ((uint32_t)pg << 8) | (uint32_t)pb;
                index[((uint32_t)pr * 3u + (uint32_t)pg * 5u + (uint32_t)pb * 7u + (uint32_t)pa * 11u) & 63u] = prev_px;
            } else {
                run = (int)(b0 & 0x3Fu);
            }
        }
        rgba_out[di * 4 + 0] = (uint8_t)((pr << 2) | (pr >> 4));
        rgba_out[di * 4 + 1] = (uint8_t)((pg << 2) | (pg >> 4));
        rgba_out[di * 4 + 2] = (uint8_t)((pb << 2) | (pb >> 4));
        rgba_out[di * 4 + 3] = pa;
    }
}

int main(int argc, char **argv) {
    if (argc == 4 && (strcmp(argv[1], "--repack8") == 0 || strcmp(argv[1], "--repack6") == 0)) {
        int is6 = (strcmp(argv[1], "--repack6") == 0);
        FILE *fi = fopen(argv[2], "rb");
        FILE *fo = fopen(argv[3], "wb");
        if (!fi || !fo) return 1;
        char magic[4];
        uint32_t ver = 0, total_slots = 0;
        if (fread(magic, 1, 4, fi) != 4 || fread(&ver, 4, 1, fi) != 1 || fread(&total_slots, 4, 1, fi) != 1) return 1;
        uint32_t out_ver = 5;
        fwrite("DSPK", 1, 4, fo);
        fwrite(&out_ver, 4, 1, fo);
        fwrite(&total_slots, 4, 1, fo);
        for (uint32_t i = 0; i < total_slots; ++i) {
            int32_t hdr[4];
            uint32_t qlen = 0;
            if (fread(hdr, 4, 4, fi) != 4 || fread(&qlen, 4, 1, fi) != 1) return 1;
            uint8_t *qin = (uint8_t *)malloc(qlen ? qlen : 1);
            if (fread(qin, 1, qlen, fi) != qlen) return 1;
            size_t npix = (size_t)hdr[0] * (size_t)hdr[1];
            uint8_t *rgba = (uint8_t *)malloc(npix * 4 + 16);
            uint8_t *qout = (uint8_t *)malloc(npix * 5 + 64);
            if (is6) qoi6_decode_to_rgba(qin, qlen, rgba, npix);
            else     qoi8_decode_to_rgba(qin, qlen, rgba, npix);
            uint32_t out_len = (uint32_t)qoi6_encode_argb(rgba, npix, qout);
            fwrite(hdr, 4, 4, fo);
            fwrite(&out_len, 4, 1, fo);
            fwrite(qout, 1, out_len, fo);
            free(qin); free(rgba); free(qout);
        }
        fclose(fi); fclose(fo);
        return 0;
    }

    if (argc < 3) return 1;
    FILE *fi = fopen(argv[1], "rb");
    FILE *fo = fopen(argv[2], "wb");
    if (!fi || !fo) return 1;
    uint32_t total_slots = 0;
    if (fread(&total_slots, 4, 1, fi) != 1) return 1;
    uint32_t ver = 5;
    fwrite("DSPK", 1, 4, fo);
    fwrite(&ver, 4, 1, fo);
    fwrite(&total_slots, 4, 1, fo);

    size_t raw_cap = 0;
    uint8_t *raw_buf = NULL, *qoi_buf = NULL;
    for (uint32_t i = 0; i < total_slots; ++i) {
        int32_t hdr[4];
        if (fread(hdr, 4, 4, fi) != 4) return 1;
        size_t npix = (size_t)hdr[0] * (size_t)hdr[1];
        if (npix > raw_cap) {
            raw_cap = npix + 4096;
            free(raw_buf); free(qoi_buf);
            raw_buf = (uint8_t *)malloc(raw_cap * 4);
            qoi_buf = (uint8_t *)malloc(raw_cap * 5 + 64);
        }
        if (fread(raw_buf, 1, npix * 4, fi) != npix * 4) return 1;
        uint32_t qoi_len = (uint32_t)qoi6_encode_argb(raw_buf, npix, qoi_buf);
        fwrite(hdr, 4, 4, fo);
        fwrite(&qoi_len, 4, 1, fo);
        fwrite(qoi_buf, 1, qoi_len, fo);
    }
    free(raw_buf); free(qoi_buf);
    fclose(fi); fclose(fo);
    return 0;
}
