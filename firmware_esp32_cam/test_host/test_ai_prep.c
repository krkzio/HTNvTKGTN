#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "ai_prep.h"

#define W 160
#define H 120
#define N 96

static uint8_t g_src[W * H * 2];
static uint8_t g_out[N * N];
static int g_fail;

static void put(int x, int y, uint16_t px)
{
    g_src[((y * W) + x) * 2] = (uint8_t)(px & 0xFFU);
    g_src[((y * W) + x) * 2 + 1] = (uint8_t)(px >> 8);
}

static void fill(uint16_t px)
{
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            put(x, y, px);
        }
    }
}

static void out_stats(int *mn, int *mx, double *mean)
{
    long sum = 0;
    *mn = 255;
    *mx = 0;
    for (int i = 0; i < N * N; i++) {
        if (g_out[i] < *mn) *mn = g_out[i];
        if (g_out[i] > *mx) *mx = g_out[i];
        sum += g_out[i];
    }
    *mean = (double)sum / (N * N);
}

static void check(const char *name, bool ok, const char *detail)
{
    printf("  [%s] %s  (%s)\n", ok ? "ĐẠT " : "LỖI ", name, detail);
    if (!ok) {
        g_fail++;
    }
}

static char g_buf[128];
#define DETAIL(...) (snprintf(g_buf, sizeof g_buf, __VA_ARGS__), g_buf)

static void solid(const char *name, uint16_t px, int want)
{
    int mn, mx;
    double mean;
    fill(px);
    ai_prep_rgb565_to_gray(g_src, W, H, g_out, N);
    out_stats(&mn, &mx, &mean);
    check(name, (abs(mn - want) <= 1) && (abs(mx - want) <= 1), DETAIL("min %d, max %d, mong đợi %d", mn, mx, want));
}

int main(void)
{
    printf("Kiểm thử ai_prep (chuẩn bị ảnh cho AI)\n\n");

    printf("P1 đổi màu sang xám\n");
    solid("trắng → 255", 0xFFFFU, 254);
    solid("đen → 0", 0x0000U, 0);
    solid("đỏ thuần → 76", 0xF800U, 76);
    solid("xanh lá thuần → 149", 0x07E0U, 149);
    solid("xanh dương thuần → 28", 0x001FU, 28);

    printf("P2 thứ tự byte little-endian\n");
    fill(0xF800U);
    check("byte đầu của điểm đỏ là 0x00", (g_src[0] == 0x00U) && (g_src[1] == 0xF8U),
          DETAIL("[0x%02X, 0x%02X]", g_src[0], g_src[1]));

    printf("P3 cắt hình vuông ở giữa\n");
    fill(0x0000U);
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < 20; x++) {
            put(x, y, 0xFFFFU);
            put(W - 1 - x, y, 0xFFFFU);
        }
    }
    {
        int mn, mx;
        double mean;
        ai_prep_rgb565_to_gray(g_src, W, H, g_out, N);
        out_stats(&mn, &mx, &mean);
        check("chỉ còn phần giữa màu đen", mx == 0, DETAIL("max %d", mx));
    }
    fill(0x0000U);
    for (int y = 0; y < H; y++) {
        put(20, y, 0xFFFFU);
    }
    ai_prep_rgb565_to_gray(g_src, W, H, g_out, N);
    check("mép trái hình vuông nằm ở cột đầu ra 0", (g_out[0] > 100) && (g_out[1] == 0),
          DETAIL("cột 0 = %d, cột 1 = %d", g_out[0], g_out[1]));

    printf("P4 thu nhỏ lấy trung bình\n");
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            put(x, y, (x % 2 == 0) ? 0xFFFFU : 0x0000U);
        }
    }
    {
        int mn, mx;
        double mean;
        ai_prep_rgb565_to_gray(g_src, W, H, g_out, N);
        out_stats(&mn, &mx, &mean);
        check("sọc 1 cột được làm mượt", (mean > 110.0) && (mean < 145.0) && (mx < 255) && (mn > 0),
              DETAIL("trung bình %.1f, min %d, max %d", mean, mn, mx));
    }

    printf("P5 lượng tử hóa sang int8\n");
    {
        const uint8_t g[3] = {0U, 128U, 255U};
        int8_t q[3];
        ai_prep_quantize(g, q, 3U);
        check("0/128/255 → -128/0/127", (q[0] == -128) && (q[1] == 0) && (q[2] == 127),
              DETAIL("%d, %d, %d", q[0], q[1], q[2]));
    }

    printf("P6 tham số sai\n");
    g_out[0] = 77U;
    ai_prep_rgb565_to_gray(NULL, W, H, g_out, N);
    ai_prep_rgb565_to_gray(g_src, 0U, H, g_out, N);
    check("không ghi đè đầu ra", g_out[0] == 77U, DETAIL("out[0] = %d", g_out[0]));

    printf("\n%s: %d lỗi\n", g_fail == 0 ? "TẤT CẢ ĐẠT" : "CÓ LỖI", g_fail);
    return (g_fail == 0) ? 0 : 1;
}
