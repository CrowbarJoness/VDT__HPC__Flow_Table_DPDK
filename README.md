# Flow Table DPDK
Đang hoàn thiện slide và báo cáo
## Lệnh chạy code
Giả định đã cài đặt sẵn DPDK
```bash
meson setup build
ninja -C build
sudo ./build/flow-dispatcher --vdev=net_ring0
