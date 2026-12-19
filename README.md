# Đế Chế 1

**Tiếng Việt** · [English](README.en.md)

## Cập nhật bản port (zaiplanet)

Bản này tiếp nối [iOSVNNews/DeChe-iOS](https://github.com/iOSVNNews/DeChe-iOS), tập trung vào điều khiển cảm ứng kiểu game chiến thuật trên điện thoại và giao diện gọn hơn.

### Điều khiển cảm ứng
- **Chạm một lần:** chọn một đơn vị, hoặc ra lệnh cho nhóm đang chọn (đi tới, khai thác, tấn công).
- **Chạm đúp vào lính hoặc dân:** chọn mọi đơn vị cùng loại đang hiện trên màn hình.
- **Kéo từ lính đang chọn:** đặt ngón lên lính đã chọn rồi kéo tới đích. Một mũi tên nét đứt chỉ hướng, vòng đích đổi màu theo lệnh: xanh là đi, vàng là khai thác, đỏ là tấn công. Nhấc tay để ra lệnh; nhấc trên thanh HUD để huỷ.
- **Hai ngón giữ yên khoảng 0,2 giây:** hiện khung chọn, hai ngón là hai góc đối diện.
- **Chạm nhanh bằng hai ngón:** bỏ chọn tất cả.
- **Đổi lựa chọn không cần bỏ chọn:** đang chọn dân hoặc lính mà chạm vào một nhà hay đơn vị khác của mình thì lựa chọn chuyển ngay sang đối tượng đó. Ngoại lệ là các lệnh có chủ đích: chạm nhà đang xây (vào phụ xây), ruộng (vào làm ruộng), thuyền vận tải (lên thuyền), lính bị thương khi đang chọn thầy tu (chữa), hoặc chạm bến khi đang chọn thuyền buôn.
- **Menu xây nhà vuốt ngang:** tất cả các nhà nằm trên một hàng thẻ. Vuốt trái/phải để xem, vuốt nhanh thì hàng trôi tiếp rồi chậm dần; mép hàng có mũi tên khi còn nhà bị khuất. Nút **Xem thêm ›** trượt sang 4 nhà kế tiếp. Không còn phải bấm "Nhà khác" để lật trang. Chạm thẻ để chọn, kéo thẻ lên bản đồ để đặt nhà như trước.
- **Hai ngón di chuyển:** kéo bản đồ; chụm hoặc mở hai ngón để thu phóng.
- **Minimap cùng hướng với bản đồ:** minimap giờ là hình thoi xoay giống màn hình chính như bản PC. Kéo bản đồ lên thì khung trắng trên minimap cũng đi lên; trước đây minimap bị lật nên khung trắng chạy ngược hướng.
- **Zoom sát hơn:** mức phóng to tối đa tăng từ 1,3× lên 2,2×, nên nhà và lính trên màn hình điện thoại đủ lớn để nhìn rõ và chạm trúng. Thanh HUD giữ nguyên kích thước khi zoom.

### Phản hồi khi ra lệnh
- Ra lệnh đi thì chỗ được chạm hiện vòng đích thu nhỏ dần cùng hoạt ảnh "move to" của bản PC.
- Ra lệnh khai thác hoặc tấn công thì khung chân của chính đối tượng nhấp nháy 3 lần, màu vàng hoặc đỏ, giống cách bản PC cho mục tiêu nhấp nháy, thay cho vòng tròn to trước đây.

### Cờ tập kết
- Chọn nhà chính, nhà lính, trường bắn, chuồng ngựa, đền, học viện, xưởng công thành hoặc bến, rồi chạm một chỗ trống trên bản đồ để cắm cờ.
- Lính mới huấn luyện từ nhà đó tự chạy tới chỗ cờ.
- Nếu cắm cờ lên cây, quặng hay bụi quả khi đang chọn nhà chính, dân mới ra sẽ đi khai thác luôn.
- Khi chọn nhà, cờ hiện trên bản đồ (màu theo người chơi, có hoạt ảnh bay) kèm đường nét đứt nối từ nhà tới cờ.

### Giao diện trong trận
- Thanh tài nguyên trên cùng mỏng hơn, chỉ chiếm khoảng 7% chiều cao màn hình. Gỗ, thực phẩm, vàng và đá dùng đúng icon trên thanh menu của bản PC thay cho chữ.
- Khi không chọn gì, thanh dưới biến mất. Chỉ còn minimap nhỏ ở góc trái và 5 nút tắt ở góc phải (Dân rảnh, Khoanh dân, Chọn quân, Nhà chính, Nhà lính), nên bản đồ chiếm gần hết màn hình.
- Khi chọn đơn vị hoặc nhà, thanh lệnh mới hiện ra, thấp hơn trước.
- Nền thanh HUD, bản đồ tổng quan và các bảng menu dùng hoạ tiết gạch đá lấy từ hộp thoại của bản PC, thay cho nền một màu.

### Bản đồ
- **Đối thủ trên bản đồ "Địa hình PC":** các bản đồ này lấy từ màn chiến dịch của bản PC nên có nhiều đảo và vùng nước. Trước đây căn cứ được đặt theo ô cố định nên AI có thể nằm trên đảo khác, không có đường bộ để đánh nhau. Giờ mọi căn cứ đều được đặt trên vùng đất liền lớn nhất, cách xa nhau, và luôn đi bộ tới nhau được, kể cả trên bản đồ nhỏ 48×48.
- **Sửa lỗi bản đồ ở lần cài đầu:** cấu hình mặc định trỏ ra ngoài danh sách bản đồ PC, làm trận đầu tiên mở một bản đồ sai. Giờ bản đồ mặc định là "Siege In Canaan" (96×96, ít nước).
- **Mở sẵn bản đồ, tắt sương mù:** trận mới mặc định thấy toàn bộ bản đồ, không có lớp phủ mờ, để dễ thấy địa hình và đối thủ. Có thể bật lại trong **Trận mới → Luật chơi & đời khởi đầu** (Có sương mù / Mở sẵn bản đồ).

### Âm thanh
- Tiếng làm việc, đánh nhau, sinh lính và nhà sập giờ nghe theo vị trí: to bình thường khi ở trong màn hình, nhỏ dần khi ra ngoài mép và tắt hẳn khi cách mép quá nửa màn hình. Tiếng cũng lệch sang loa trái hoặc phải theo chỗ phát ra. Trước đây mọi tiếng trên toàn bản đồ đều phát to như nhau.
- **Đủ bộ tiếng của bản PC**, lấy theo bảng âm thanh trong `empires.dat` (Rise of Rome). Trước đây mọi nhà dùng chung tiếng nhà lính và lính nào cũng nói giọng dân.
  - **Khi chọn:** mỗi loại nhà và lính có tiếng riêng, như nhà ở, kho, chợ, đền, tháp, kỳ quan, lính bộ, kỵ binh, voi, lạc đà, xe bắn đá và thuyền.
  - **Khi ra lệnh:** dân trả lời đúng theo việc được giao (chặt cây, đào mỏ, hái quả, săn, làm ruộng, xây, sửa nhà). Lính dùng tiếng nhận lệnh và tiếng đi của loại mình. Đặt móng nhà có tiếng của thợ xây.
  - **Khi đánh và làm việc:** tiếng kiếm, cung, ná, xe bắn đá, nỏ lớn, voi, sư tử, cá sấu, thuyền lửa; tiếng búa, rìu, cuốc, hái quả, làm ruộng, săn. Phát đúng lúc đòn đánh trúng.
  - **Khi chết:** tiếng ngựa, voi, lạc đà, xe ngựa, thuyền chìm, máy bắn vỡ, nhà sập.
  - **Báo tin:** lính vừa ra (của mình), nhà xây xong, nghiên cứu xong, lên đời, ruộng hết lương thực và tiếng báo bị tấn công (nhiều nhất 20 giây một lần, như PC).
- **Âm thanh nền theo địa hình**, giống `handle_terrain_sound` của PC: cứ 20 giây, loại đất chiếm nhiều nhất trên màn hình (cỏ, nước, sa mạc hoặc rừng) phát một đoạn gió, chim, sóng hay tiếng rừng, dài 6 giây rồi nhỏ dần. Nhạc nền trong trận vẫn phát như cũ.
- Tiếng chỉ được giải mã lần đầu khi phát, nên app không tốn thêm nhiều RAM.
### Cài đặt
- Thêm **Cài đặt → Hình & âm thanh → Cỡ chữ HUD trong trận**, gồm 5 mức từ 85% đến 145%. Lựa chọn được lưu lại.
- **Hình sắc nét (điểm ảnh đều)**, bật sẵn trong **Cài đặt → Hình & âm thanh**. Hình gốc của bản PC được phóng theo tỉ lệ lẻ (khoảng 1,6–2,6 lần), nên trước đây có điểm ảnh to hơn điểm bên cạnh và viền bị răng cưa, lấp lánh khi kéo bản đồ. Giờ mỗi điểm ảnh gốc chiếm một ô đều nhau, chỉ đường ranh giữa hai điểm được trộn màu; hình bóng của lính, nhà và mép ô đất giữ nguyên. Chữ không bị ảnh hưởng. Tắt mục này để về cách vẽ cũ.

### Mượt hơn
- Lính được vẽ ở vị trí nội suy giữa hai nhịp mô phỏng. Mô phỏng chạy 30 lần mỗi giây, còn màn hình làm mới 60–120 lần, nên lính không còn giật từng bước khi di chuyển.
- **Hết khựng mỗi giây khi có nhiều máy:** trước đây mọi đối thủ máy cùng "suy nghĩ" trong một nhịp, mỗi máy mất khoảng 6–10 ms, nên với 7 máy nhịp đó kéo dài tới 46–69 ms. Giờ mỗi máy suy nghĩ ở một nhịp riêng trong giây; nghiên cứu và lên đời vẫn tính đúng mỗi giây một lần. Nhịp mô phỏng chậm nhất giảm còn khoảng 9–12 ms.
- **Màn hình không phải chờ mô phỏng:** thanh HUD, sương mù và kiểu nhà theo đời trước đây hỏi thẳng máy chủ trong trận mỗi khung hình, nên phải đứng chờ khi nhịp mô phỏng đang chạy. Giờ trong lúc mô phỏng chạy, màn hình dùng bản chụp gần nhất thay vì chờ. Trong thử nghiệm với khoảng 1.900 đơn vị, lần khựng dài nhất ở phần sương mù giảm từ 18–21 ms xuống 0,2 ms, ở HUD từ 82 ms xuống 2,6 ms.

### Cài đặt và định danh
- Game luôn chạy ngang, kể cả màn hình khởi động.
- Bundle ID đổi thành `com.zaiplanet.deche`. iOS coi đây là một app riêng: cài song song được với bản iOSVN, nhưng không dùng chung dữ liệu lưu. Nếu muốn mang trận cũ sang, hãy xuất file `.deche` từ bản cũ rồi nhập vào bản này.

### Nhật ký phiên bản
| Phiên bản | Ngày | Thay đổi chính |
|---|---|---|
| **1.3.6** | 18/12/2026 | Chế độ **Hình sắc nét (điểm ảnh đều)**, bật sẵn, tắt được trong Cài đặt. Hết khựng mỗi giây khi có nhiều đối thủ máy: mỗi máy suy nghĩ ở một nhịp riêng, nhịp mô phỏng chậm nhất giảm từ 46–69 ms còn 9–12 ms. Màn hình không còn đứng chờ mô phỏng: lần khựng dài nhất của sương mù giảm từ 18–21 ms còn 0,2 ms, của HUD từ 82 ms còn 2,6 ms. Smoke test kiểm tra việc chạm để đổi lựa chọn mà không cần bỏ chọn. |
| **1.3.5** | 17/12/2026 | Đủ bộ tiếng của bản PC (khi chọn, ra lệnh, đánh, chết, báo tin) và âm thanh nền theo địa hình, 20 giây một lần như PC. |
| **1.3.4** | 17/12/2026 | Menu xây nhà vuốt ngang thay cho nút "Nhà khác". |
| **1.3.3** | 17/12/2026 | Minimap xoay cùng hướng với bản đồ chính. |
| **1.3.2** | 17/12/2026 | Tiếng nhỏ dần theo khoảng cách và lệch trái/phải theo vị trí. Mục tiêu nhấp nháy như PC. Bỏ ép xoay màn hình. |
| **1.3.1** | 17/12/2026 | Luôn chạy ngang ngay từ lúc mở app. |
| **1.3** | 17/12/2026 | Hiện số phiên bản dưới icon. Zoom sát hơn (tối đa 2,2×). Căn cứ trên bản đồ "Địa hình PC" luôn đi bộ tới nhau được. Mặc định mở sẵn bản đồ. |
| Trước 1.3 | 16/12/2026 | Điều khiển cảm ứng kiểu RTS, phản hồi khi ra lệnh, cờ tập kết, HUD gọn theo phong cách bản PC. |

#### Ảnh chụp bản 1.3.6 (iPhone 16, màn hình ngang, trên simulator)

**Đổi lựa chọn bằng một lần chạm.** Đang chọn dân, chạm nhà chính thì lựa chọn chuyển sang nhà chính (khung trắng, thanh dưới hiện Xin dân, Lên đời 2 và hàng đợi). Chạm lại dân thì quay về thanh lệnh của dân. Không cần bấm Bỏ chọn.

![Ba bước đổi lựa chọn: dân, nhà chính, rồi lại dân](docs/screenshots/v1.3.6-selection-switch.jpg)

**Hình sắc nét (điểm ảnh đều).** Cùng một cảnh, chụp cách nhau 2 khung hình, phóng to 3 lần để dễ thấy. Bên trái (cách vẽ cũ) có điểm ảnh to, điểm nhỏ và viền răng cưa; bên phải mỗi điểm ảnh gốc đều nhau, viền mượt hơn mà không bị nhoè.

![So sánh tắt và bật Hình sắc nét quanh nhà chính](docs/screenshots/v1.3.6-sharp-pixels.jpg)

Mục bật/tắt nằm trong **Cài đặt → Hình & âm thanh**:

![Cài đặt Hình & âm thanh với mục Hình sắc nét](docs/screenshots/v1.3.6-settings.jpg)

---

Đế Chế Rebuild 1 là bản Đế Chế cho iPhone và iPad, có điều khiển cảm ứng và chơi với tối đa 7 đối thủ máy. Bạn cũng có thể rủ bạn bè tạo phòng LAN. Đây là dự án của người hâm mộ, không phải bản phát hành chính thức của Microsoft.

**[Tải Đế Chế Rebuild 1](https://github.com/iOSVNNews/DeChe-iOS/releases/latest/download/DeChe-Rebuild-1.ipa)** · [Xem các bản phát hành](https://github.com/iOSVNNews/DeChe-iOS/releases) · [Báo lỗi](https://github.com/iOSVNNews/DeChe-iOS/issues)

![Căn cứ Yamato bên bờ sông trên bản đồ Birth of Rome](docs/screenshots/rome-wide.png)

## Cài game

Game chạy ngang trên iPhone và iPad từ iOS 15. Tải `DeChe-Rebuild-1.ipa` trong mục **Assets** của bản phát hành mới nhất. Ký IPA bằng chứng chỉ cá nhân của riêng bạn trước khi cài; lần đầu mở, đợi game giải nén dữ liệu.

- **Miễn phí:** Dùng [Sideloadly](https://sideloadly.io/) trên Windows hoặc macOS, kết nối iPhone rồi chọn file IPA và ký bằng Apple ID cá nhân. Nếu thích quản lý app ngay trên iPhone, dùng AltStore Classic: cài AltServer trên [Windows](https://faq.altstore.io/altstore-classic/how-to-install-altstore-windows) hoặc [macOS](https://faq.altstore.io/altstore-classic/how-to-install-altstore-macos), sau đó nhập IPA từ **My Apps → +**.
- **Ký theo tài khoản developer cá nhân trả phí:** Đăng ký [Apple Developer Program](https://developer.apple.com/help/account/membership/program-enrollment). Để ký kiểu Ad Hoc, cần chứng chỉ phân phối và [hồ sơ ký có UDID của thiết bị](https://developer.apple.com/help/account/provisioning-profiles/create-an-ad-hoc-provisioning-profile/). Đây là lựa chọn trả phí, không bắt buộc nếu chỉ muốn chơi thử. Không gửi mật khẩu Apple ID hoặc khóa ký cho người bán chứng chỉ.
- Nếu iPhone yêu cầu, bật [Chế độ nhà phát triển](https://developer.apple.com/documentation/xcode/enabling-developer-mode-on-a-device) trong **Cài đặt → Quyền riêng tư & Bảo mật**.

Nếu đang dùng bản cũ, **sao lưu file trận trước khi cập nhật**. Bản này nhận diện hai định dạng lưu offline khác nhau của v1.0.80 và v1.0.92. Việc mở trận không ghi đè tệp cũ. Nếu có thể, hãy lưu tiếp vào một ô trống. Đừng xóa app cũ trước khi giữ một bản sao.

## Vào trận

- **Chơi một mình:** Bấm **Chơi mới → Bản đồ & người chơi** để chọn bản đồ, quân, số đối thủ và độ khó, rồi bấm **Bắt đầu trận**. Muốn thử trận 8 bên như trong ảnh, chọn **Birth of Rome** và đặt **7 đối thủ**.
- **Chiến dịch:** Trận mới dùng số phe và liên minh của kịch bản PC, không lấy số đối thủ đặt cho chơi đơn. Nếu bản lưu cũ đã thiếu phe, hãy bắt đầu lại màn đó; cập nhật không tự thêm phe vào trận đang chơi.
- **Đời khởi đầu:** Trong **Chơi mới → Luật chơi & đời khởi đầu**, chọn riêng đời I–IV cho bạn và cho các đối thủ AI. Mặc định cả hai bắt đầu ở đời I. Các công nghệ vẫn cần nghiên cứu. Chiến dịch, phòng online và trận đã lưu giữ nguyên đời riêng.
- **Bản đồ và đội:** Chọn **Random** để đổi địa hình và khu vực xuất phát mỗi trận. Với 3 đối thủ, chọn **Chia đội → Tùy chỉnh** rồi xếp **1, 1, 2, 2** để chơi 2 đấu 2. Có 10 kiểu Random và kích thước từ 72 đến 250 ô mỗi cạnh.
- **Chọn ngôn ngữ:** Mở **Cài đặt → Ngôn ngữ**. Giao diện đổi ngay và nhớ lựa chọn. Một số câu ở tiếng Bồ Đào Nha và Indonesia còn dùng tiếng Anh. Tên bản đồ, lời dẫn chiến dịch và tin nhắn người chơi vẫn giữ nguyên nội dung gốc.
- **Chơi cùng bạn:** Một máy tạo phòng, các máy khác vào cùng Wi-Fi rồi chọn phòng. Nếu không thấy phòng, nhập IP nội bộ và cổng do chủ phòng cung cấp. Có thể nhập địa chỉ máy chủ từ xa nếu máy chủ đó đã được cấu hình; repo không vận hành máy chủ chung.
- **Nhập trận offline:** Mở **Tiếp tục trận → Nhập .deche** kể cả khi cả 12 ô đều trống. Trong ứng dụng Tệp, chọn bản lưu offline (tối đa 16 MB), sau đó chọn ô đích. Nếu ô đã có dữ liệu, kiểm tra số ô rồi xác nhận **Ghi đè**. **Hủy nhập** không thay đổi dữ liệu. Tệp nguồn không bị di chuyển. Không dùng bản lưu online.
- **Xóa trận offline:** Ở **Tiếp tục trận**, chọn **Xóa** bên cạnh ô lưu, kiểm tra số ô rồi xác nhận **Xóa** trong hộp thoại. Thao tác này không thể hoàn tác.
- **Lưu trận:** Trong trận, chọn **Menu → Lưu trận** rồi chọn một trong 12 ô. Chạm lại để xác nhận ghi đè. Để chơi tiếp offline, nhấn **Tiếp tục trận** ở màn hình chính rồi chọn ô đã lưu. Bản lưu online chỉ nằm trên máy chủ phòng và mở lại từ màn tạo phòng. Bản lưu offline nằm riêng. Cheat chỉ có trong chế độ offline.

[Hướng dẫn điều khiển, xây nhà và làm ruộng](docs/GAMEPLAY.md)

**English:** Download `DeChe-Rebuild-1.ipa` from [Releases](https://github.com/iOSVNNews/DeChe-iOS/releases). On first launch, open **Cài đặt → Ngôn ngữ → English**. The interface switches immediately.

## Nếu gặp lỗi

Để bắt lỗi, hãy thử lại thao tác gặp sự cố. Nếu game thoát, mở lại rồi chọn **Cài đặt → Giới thiệu → Xuất log**. Mở **Tệp → Trên iPhone/iPad → Đế Chế Rebuild 1 → DeChe-diagnostics.txt**. Mỗi lần xuất sẽ thay bản báo cáo trước. Game giữ tối đa 128 mốc gần nhất, kể cả trước khi mở lại, với giờ UTC, nền tảng, bản dựng, chế độ, số ô và mã sự kiện. Không ghi tên, chat, địa chỉ hay nội dung trận vào báo cáo. Không có dữ liệu nào được tự gửi. Chỉ đính kèm tệp này nếu bạn muốn, không dùng `log.txt` thô.

Mở một [GitHub issue](https://github.com/iOSVNNews/DeChe-iOS/issues) và ghi phiên bản game, đời máy, bản iOS, các bước làm lỗi xuất hiện và bạn đang chơi offline hay online. Với lỗi lưu/tải, ghi thêm bản đồ, số người và bản lưu được tạo từ phiên bản nào. Ảnh hoặc video ngắn rất hữu ích.

Game đã có 64 địa hình từ bản PC, nhưng điều kiện thắng của một số màn chiến dịch và các luật công nghệ chưa giống bản gốc hoàn toàn.

## Mã nguồn và ghi công

Mã nguồn bản iOS dùng [GPLv3 hoặc mới hơn](LICENSE). Engine [aoe](https://github.com/folkertvanverseveld/aoe) của Folkert van Verseveld giữ giấy phép Apache 2.0; bộ đọc dữ liệu PC dựa trên [decheonline](https://github.com/ericsnguyen9941/decheonline). Nhạc được chuyển bằng [FluidSynth](https://www.fluidsynth.org/) và bộ tiếng FluidR3 GM. Age of Empires, Rise of Rome và tài nguyên gốc thuộc Microsoft và Ensemble Studios; giấy phép mã nguồn không áp dụng cho các tài nguyên đó.

[Cách build và kiểm thử](docs/BUILD.md) · [Đối chiếu dữ liệu PC](docs/DATA-SOURCES.md) · [Giấy phép các thành phần](NOTICE.md)
