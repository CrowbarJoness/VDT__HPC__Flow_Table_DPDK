# Flow Table DPDK
Đang hoàn thiện slide và báo cáo \
Toàn bộ code nằm trong file **main.c**, các file code còn lại được viết trong quá trình học về DPDK
## Lệnh chạy code
Giả định đã cài đặt sẵn DPDK
```bash
meson setup build
ninja -C build
sudo ./build/flow-dispatcher --vdev=net_ring0
