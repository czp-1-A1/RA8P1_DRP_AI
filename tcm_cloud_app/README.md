# TCM Cloud App

鏈洰褰曟槸鏁寸悊鍚庣殑姝ｅ紡鏈湴浜戠宸ョ▼锛屽師闃熷弸浜ゆ帴鐩綍淇濈暀涓嶅姩銆?
## 鍚姩

鎺ㄨ崘鍦?PowerShell 杩愯锛?
```powershell
cd E:\RA8P1_1\基于RA8P1中医四诊的望闻问切的智能终端\tcm_cloud_app
powershell -ExecutionPolicy Bypass -File .\run.ps1
```

濡傛灉 VSCode 閫夋嫨鐨?Python 鐜宸茬粡瀹夎渚濊禆锛屼篃鍙互鐩存帴杩愯锛?
```powershell
cd E:\RA8P1_1\基于RA8P1中医四诊的望闻问切的智能终端\tcm_cloud_app
python app.py
```

榛樿鏈嶅姟鍦板潃锛?
- 鍚庣绠＄悊锛歚http://172.20.10.6:5000/backend`
- 鎵嬫満绔櫥褰曪細`http://172.20.10.6:5000/mobile`
- 鏉跨涓婁紶锛歚POST http://172.20.10.6:5000/api/upload-record`
- 姝ｅ紡涓婁紶鍒悕锛歚POST http://172.20.10.6:5000/api/device/record/upload`

濡傛灉鐢佃剳鐑偣 IP 鏀瑰彉锛屽彧闇€瑕佹敼 `app.py` 閲岀殑榛樿 `BASE_URL`锛屾垨鍚姩鍓嶈缃幆澧冨彉閲忥細

```powershell
$env:BASE_URL="http://鏂扮殑IP:5000"
```
