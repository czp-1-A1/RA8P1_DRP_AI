set pagination off
shell powershell -NoProfile -ExecutionPolicy Bypass -Command "New-Item -ItemType Directory -Force 'E:/RA8P1_1/0/captures' | Out-Null"

dump binary memory E:/RA8P1_1/0/captures/01_camera_yuv422.bin 0x6812C700 0x68216D00
dump binary memory E:/RA8P1_1/0/captures/02_raw_mask.bin 0x68EEF200 0x68F64500
dump binary memory E:/RA8P1_1/0/captures/03_mask.bin 0x68C00000 0x68C75300
dump binary memory E:/RA8P1_1/0/captures/04_model_input.rgb 0x68CEA600 0x68D1A600

echo Wrote 800x600 tongue debug buffers to E:/RA8P1_1/0/captures\n
