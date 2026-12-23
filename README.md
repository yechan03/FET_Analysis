# AD5941 · ADICUP3029

AD5941 아날로그 프런트엔드를 ADICUP3029에서 제어하는 C 펌웨어 프로젝트입니다.
ADuCM3029가 SPI로 바이어스와 측정 경로를 설정하고, ADC 데이터를 읽어 UART로 전송합니다.

## Project Structure

| 경로 | 역할 |
| --- | --- |
| [Docs/](Docs/) | 실험별 회로 구성, 실행 방법, 분석 자료 |
| [results/](results/) | 측정 데이터, 그래프, 배선도 |
| [lib/](lib/) | Analog Devices AD5940/AD5941 드라이버 |
| [main.c](main.c) · [ADICUP3029Port.c](ADICUP3029Port.c) | MCU 초기화, UART, SPI 및 보드 제어 |
| [AD5940Main.c](AD5940Main.c) · [Amperometric.c](Amperometric.c) | 전류 측정 시퀀스와 데이터 처리 |
| [hsdc.c](hsdc.c) · `mos_*.h` | 고속 신호 경로 설정과 측정 루틴 |
| [build.ps1](build.ps1) · [verify.py](verify.py) | Arm Compiler 6 빌드 및 Intel HEX 검증 |
| [monitor.ps1](monitor.ps1) | 시리얼 출력 수신 및 로그 저장 |

## Development

Windows에서 Keil MDK, Arm Compiler 6, Python 3.10 이상을 사용합니다.
[빌드 스크립트](build.ps1) 상단에서 컴파일러와 ADuCM302x_DFP, CMSIS 경로를 확인하세요.

저장소 루트에서 사용 가능한 빌드 옵션을 확인하고, [Docs](Docs/)의 해당 실험 문서에 따라 대상을 선택합니다.

```powershell
Get-Command .\build.ps1 -Syntax
```

빌드 결과와 UART 로그는 Git에서 제외된 `build/`에 저장됩니다. 빌드는 보드에 펌웨어를 기록하지 않습니다.

## References

[ADI 예제](https://github.com/analogdevicesinc/ad5940-examples/tree/ae917b6/examples/AD5940_Amperometric) · [라이선스](LICENSE)
