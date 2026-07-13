# Flow Table DPDK
Toàn bộ code nằm trong file **main.c**, các file code còn lại được viết trong quá trình học về DPDK \
[Link báo cáo](https://docs.google.com/document/d/1ABibkiE9Uv3KTWIXtpH078_ggKlbYLYHTsFmtQN4piA/edit?usp=sharing) \
[Link slide](https://docs.google.com/presentation/d/1zb8lae3CtkWhHyxeOKLnHfPg-TThwvw2j5QqOxmPRdU/edit?usp=sharing)
## Lệnh chạy code
Giả định đã cài đặt sẵn DPDK
```bash
meson setup build
ninja -C build
sudo ./build/flow-dispatcher --vdev=net_ring0
