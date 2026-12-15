/**
 * @file    test_util.c
 * @brief   Định nghĩa duy nhất của các bộ đếm kiểm thử khai báo trong test_util.h.
 * @details Tệp này được liên kết vào mọi chương trình test (xem add_host_test()
 *          trong CMakeLists.txt). Nhờ chỉ có một bản định nghĩa, mọi tệp .c của
 *          cùng một test dùng chung bộ đếm, và TEST_SUMMARY() thấy hết các lỗi.
 */
#include "test_util.h"

uint32_t g_test_checks = 0U;

uint32_t g_test_failures = 0U;
