/**
 * @file    secrets.example.h
 * @brief   Mẫu thông tin bí mật: Wi-Fi và địa chỉ server PC (spec.md mục 4.2, D08).
 * @details Chép tệp này thành secrets.h trong cùng thư mục rồi điền giá trị thật.
 *          secrets.h nằm trong .gitignore, không bao giờ được commit.
 */
#ifndef SECRETS_H
#define SECRETS_H

/** Tên mạng Wi-Fi 2.4 GHz. */
#define WIFI_SSID      "your-ssid"

/** Mật khẩu Wi-Fi. */
#define WIFI_PASSWORD  "your-password"

/** Địa chỉ IPv4 của PC chạy http_server.py. */
#define SERVER_IP      "192.168.1.10"

/** Cổng TCP của http_server.py. */
#define SERVER_PORT    (5000U)

#endif /* SECRETS_H */
