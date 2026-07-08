set pagination off
shell powershell -NoProfile -ExecutionPolicy Bypass -Command "New-Item -ItemType Directory -Force 'E:/RA8P1_1/0/captures' | Out-Null"

dump binary memory E:/RA8P1_1/0/captures/04_model_input.rgb g_tongue_model_input_addr g_tongue_model_input_addr+196608

echo Wrote tongue model input to E:/RA8P1_1/0/captures/04_model_input.rgb\n
