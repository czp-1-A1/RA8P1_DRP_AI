set pagination off
shell powershell -NoProfile -ExecutionPolicy Bypass -Command "New-Item -ItemType Directory -Force 'E:/RA8P1_1/0/captures' | Out-Null"

dump binary memory E:/RA8P1_1/0/captures/01_camera_yuv422.bin g_camera_yuv422 g_camera_yuv422+960000
dump binary memory E:/RA8P1_1/0/captures/02_raw_mask.bin g_tongue_debug_raw_mask_addr g_tongue_debug_raw_mask_addr+480000
dump binary memory E:/RA8P1_1/0/captures/03_mask.bin g_tongue_mask_addr g_tongue_mask_addr+480000
dump binary memory E:/RA8P1_1/0/captures/04_model_input.rgb g_tongue_model_input_addr g_tongue_model_input_addr+196608

echo Wrote tongue debug buffers to E:/RA8P1_1/0/captures\n
