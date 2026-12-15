/**
 * @file    test_util.h
 * @brief   Bộ macro kiểm thử tối giản cho test C chạy trên PC.
 * @details Mỗi test là một chương trình riêng, có thể gồm nhiều tệp .c; mọi tệp
 *          đều include tệp này và dùng chung một bộ đếm (định nghĩa trong
 *          test_util.c, được liên kết vào mọi test). TEST_ASSERT* đếm số kiểm
 *          tra và số lỗi; TEST_SUMMARY() in tổng kết và trả mã thoát (0 khi
 *          không có lỗi, 1 khi có lỗi) để ctest đọc.
 */
#ifndef TEST_UTIL_H
#define TEST_UTIL_H

#include <inttypes.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

/** Số lần kiểm tra đã chạy (định nghĩa trong test_util.c). */
extern uint32_t g_test_checks;

/** Số lần kiểm tra thất bại (định nghĩa trong test_util.c). */
extern uint32_t g_test_failures;

/** Kiểm tra một điều kiện; sai thì in vị trí và tăng bộ đếm lỗi. */
#define TEST_ASSERT(cond)                                                     \
    do {                                                                      \
        g_test_checks++;                                                      \
        if (!(cond)) {                                                        \
            g_test_failures++;                                                \
            (void)printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
        }                                                                     \
    } while (false)

/**
 * So sánh hai số không dấu, đổi về uint64_t (kiểu không dấu rộng nhất dự án
 * dùng) để không mất bit cao. Chỉ dùng cho số không dấu: số âm bị đổi thành
 * số rất lớn (ví dụ -1 thành UINT64_MAX), nên -1 khác 0xFFFFFFFFU.
 */
#define TEST_ASSERT_EQ_U(a, b)                                                \
    do {                                                                      \
        const uint64_t test_a_ = (uint64_t)(a);                               \
        const uint64_t test_b_ = (uint64_t)(b);                               \
        g_test_checks++;                                                      \
        if (test_a_ != test_b_) {                                             \
            g_test_failures++;                                                \
            (void)printf("  FAIL %s:%d: %s == %s (%" PRIu64 " != %" PRIu64    \
                         ")\n", __FILE__, __LINE__, #a, #b, test_a_, test_b_); \
        }                                                                     \
    } while (false)

/** So sánh hai chuỗi kết thúc bằng '\0'. */
#define TEST_ASSERT_EQ_STR(a, b)                                              \
    do {                                                                      \
        const char *test_sa_ = (a);                                           \
        const char *test_sb_ = (b);                                           \
        g_test_checks++;                                                      \
        if ((test_sa_ == NULL) || (test_sb_ == NULL) ||                       \
            (strcmp(test_sa_, test_sb_) != 0)) {                              \
            g_test_failures++;                                                \
            (void)printf("  FAIL %s:%d: \"%s\" != \"%s\"\n",                  \
                         __FILE__, __LINE__,                                  \
                         (test_sa_ != NULL) ? test_sa_ : "(null)",            \
                         (test_sb_ != NULL) ? test_sb_ : "(null)");           \
        }                                                                     \
    } while (false)

/** Chạy một hàm test kiểu void fn(void) và in tên của nó. */
#define RUN_TEST(fn)                                                          \
    do {                                                                      \
        (void)printf("RUN  %s\n", #fn);                                       \
        fn();                                                                 \
    } while (false)

/** In tổng kết; dùng làm giá trị trả về của main(): 0 = qua, 1 = có lỗi. */
#define TEST_SUMMARY()                                                        \
    ((void)printf("%lu checks, %lu failures\n",                               \
                  (unsigned long)g_test_checks,                               \
                  (unsigned long)g_test_failures),                            \
     (g_test_failures == 0U) ? 0 : 1)

#endif /* TEST_UTIL_H */
