# MU Online 0.97k — Hướng dẫn Build & Cài trên iPhone (Developer Mode)

Bản iOS dùng chung 100% mã nguồn C++ trong `client/` (bao gồm hệ thống **Touch HUD**, chạm trực tiếp 1 chạm không phụ thuộc con trỏ, **OpenGL ES 3.0 UBO GPU Skinning**, và màn hình tải dữ liệu tự động `IOSBootstrap.mm`).

File `.ipa` xuất ra rất nhẹ (~10–15 MB). Khi mở game lần đầu trên iPhone, game sẽ tự động tải gói dữ liệu `mu_assets.zip` (~210 MB) từ server OTA nội bộ trên máy tính Windows của bạn.

---

## Bước 1: Tạo file `.ipa` tự động trên GitHub Actions (không cần máy Mac)

1. Push code lên repository GitHub của bạn.
2. Vào tab **Actions** → chọn workflow **Mobile iOS Build (IPA)** → bấm **Run workflow**.
3. Chờ khoảng 3–5 phút để GitHub build xong trên `macos-15`.
4. Trong trang kết quả của lượt chạy, kéo xuống mục **Artifacts** và tải **`mu97k-ios-unsigned-ipa`** về máy Windows → giải nén lấy file `mu97k-ios-unsigned.ipa`.

*(Nếu bạn có máy Mac cài Xcode 15+, chỉ cần chạy `./mobile/ios/build-ipa.sh` trực tiếp trên Mac; hoặc thêm `--bundle-assets /path/to/mu_assets.zip` nếu muốn đóng gói sẵn toàn bộ dữ liệu vào `.ipa`.)*

---

## Bước 2: Bật Chế độ Nhà phát triển (Developer Mode) trên iPhone

1. Kết nối iPhone với máy tính Windows bằng cáp USB và bấm **Tin cậy (Trust)** trên iPhone.
2. Trên iPhone, vào **Cài đặt (Settings)** → **Quyền riêng tư & Bảo mật (Privacy & Security)** → kéo xuống cuối bật **Chế độ nhà phát triển (Developer Mode)** → khởi động lại máy và xác nhận bật.

---

## Bước 3: Cài `.ipa` lên iPhone từ Windows (Sideloadly hoặc AltStore)

### Cách khuyên dùng: **Sideloadly** (nhanh nhất trên Windows)
1. Cài **iTunes** (bản tải trực tiếp từ Apple, không phải Microsoft Store) và **Sideloadly** trên Windows.
2. Mở Sideloadly, cắm cáp iPhone vào PC.
3. Kéo thả file `mu97k-ios-unsigned.ipa` vào ô IPA của Sideloadly.
4. Nhập **Apple ID** của bạn (tài khoản Apple miễn phí ký được 7 ngày; tài khoản Apple Developer trả phí ký được 1 năm) → bấm **Start**.
5. Sau khi cài xong, trên iPhone vào **Cài đặt** → **Cài đặt chung (General)** → **Quản lý VPN & Thiết bị (VPN & Device Management)** → chọn Apple ID của bạn → bấm **Tin cậy (Trust)**.

---

## Bước 4: Mở game & tải dữ liệu tự động lần đầu qua Wi-Fi nội bộ

1. Đảm bảo iPhone và máy tính Windows đang kết nối **cùng một mạng Wi-Fi**.
2. Trên máy tính Windows, chạy **`mobile/android/Start-OTA-Server.bat`** (cổng `8097`).
   - Terminal sẽ hiển thị dòng: `iOS Assets URL : http://<IP-PC>:8097/mu_assets.zip`
3. Mở **MU Online 97K** trên iPhone:
   - Nếu iOS hỏi quyền truy cập mạng cục bộ (*Local Network*), bấm **Cho phép (Allow)**.
   - Màn hình tải dữ liệu sẽ tự động tải `http://192.168.1.222:8097/mu_assets.zip` (nếu IP máy tính của bạn khác `192.168.1.222`, chỉ cần sửa trực tiếp trong ô URL trên màn hình rồi bấm **Tải lại**).
   - Game sẽ tự tải (~210 MB) và giải nén vào thư mục **Documents** của app rồi tự động vào thẳng game!

---

## Cách cài 1 chạm trực tiếp bằng Safari trên iPhone (`itms-services://`)

Server `mobile/android/Start-OTA-Server.bat` chạy song song **HTTP `:8097`** và **HTTPS `:8443`** (tự tạo chứng chỉ Root CA nội bộ cho IP máy tính của bạn).

### Chuẩn bị file `.ipa` đã ký (để iOS cho phép cài trực tiếp từ Safari)
- **Tự ký trên GitHub Actions**: Vào **Settings → Secrets and variables → Actions** trên repo GitHub của bạn, thêm 3 secret:
  - `IOS_CERT_P12_BASE64`: nội dung base64 của chứng chỉ `.p12` (Apple Developer Ad-Hoc hoặc Enterprise)
  - `IOS_CERT_PASSWORD`: mật khẩu của file `.p12`
  - `IOS_PROVISION_PROFILE_BASE64`: nội dung base64 của file `.mobileprovision` (đã thêm UDID iPhone)
  - Chạy workflow **Mobile iOS Build (IPA)** → tải artifact **`mu97k-ios-signed-ipa`** và đặt vào `mobile/ios/mu97k-ios-signed.ipa`.
- *(Hoặc nếu bạn đã ký `.ipa` sẵn bằng công cụ ký chứng chỉ khác, chỉ cần chép vào `mobile/ios/mu97k-ios-signed.ipa`.)*

### Bấm link trên Safari iPhone để tự cài
1. Khởi động `mobile/android/Start-OTA-Server.bat` trên Windows (mở cả cổng `8097` và `8443` trong Windows Firewall nếu được hỏi).
2. Trên iPhone (cùng Wi-Fi), mở **Safari** vào `http://192.168.1.222:8097/`.
3. **Bước 1 (chỉ làm 1 lần duy nhất trên mỗi iPhone)**:
   - Bấm **Cài chứng chỉ tin cậy mạng LAN** → **Cho phép**.
   - Vào **Cài đặt → Đã tải hồ sơ về → Cài đặt**.
   - Vào **Cài đặt → Cài đặt chung → Giới thiệu → Cài đặt tin cậy chứng nhận** → bật **MU97k Local OTA Root CA**.
4. **Bước 2 (bấm là tự cài!)**:
   - Quay lại Safari, bấm **Cài trực tiếp MU Online 97K lên iPhone** → bấm **Cài đặt** → icon game sẽ tự tải và cài ra màn hình chính.
5. Mở game lần đầu để tự động tải gói dữ liệu `mu_assets.zip` (~210 MB) qua Wi-Fi nội bộ.

---

## Chỉnh sửa `Config.ini` trên iPhone

Do `UIFileSharingEnabled` đã được bật trong `Info.plist`, bạn có thể mở app **Tệp (Files)** trên iPhone → **Trên iPhone (On My iPhone)** → **MU Online 97K** để xem hoặc chỉnh sửa trực tiếp `Config.ini` (IP server game, độ phân giải, âm thanh...) bất cứ lúc nào.
