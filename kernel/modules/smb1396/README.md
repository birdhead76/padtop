# qcom_smb1396_cp

- 출처: github.com/stoicocimihaita/ubuntu-desktop-lenovo-q706f (GPL-2.0). 여기에 TB371FC용 수정을 더함
- TB371FC는 칩이 1개이고 **i2c16(888000)의 0x34**. i2c15의 0x34~0x37은 스피커 앰프이니 Q706F의 dts를 그대로 쓰지 말 것
- 칩 번호만 읽고 켜지 않는다. 켜려면 `allow_enable=1`로 모듈을 올려야 한다. 출력이 배터리에 바로 붙으므로 PPS 전압 제어 없이 켜지 말 것
- 전원을 넣어 시험한 적 없음(원 작성자도 없음)

## 상태 값 (2026-12-25 10:46, 켜지 않고 읽기만)

충전 중: 9V 3A, 배터리 4.01V 2.95A 23.4도

- 0x0103~0105 = 03 51 35 (rev 3, Qualcomm PMIC, subtype 0x35)
- INPUT_STATUS 0x2609 = 00 (USB/무선 입력 둘 다 없음으로 표시)
- INT_RT_STS 0x2610 = 30 (USB_IN/WLS_IN 저전압), 0x2710 = 00
- SL_SWITCH_EN 0x2631 = 00 (스위처 끔), MODE_STATUS 0x2641 = 08 (SMB_EN=0, DIV2_EN=1)
- OFF_WIN 0x2642 = 00, OFF_VIN 0x2643 = 03 (USB_IN/WLS_IN 저전압), OFF_FAULT 0x2644 = 00
- 설정: 2632=04 2634=ec 2635=02 2636=00 2637=05 2656=03 2669=15 2671=12 267a=ef 2682=80 2683=32 27c3=62
- 9V가 들어오는데 USB_IN 저전압으로 나오는 이유는 미확정. SMB_EN이 꺼져 있어 입력 감지가 쉬는 것일 수 있음(추정)
- 읽는 법: `sudo i2ctransfer -f -y 16 w2@0x34 0x26 0x10 r1` 또는 `/sys/class/power_supply/smb1396-cp/pump_status`

## 온도 읽기 (2026-12-25 10:49)

- 순정은 PM8150B ADC의 0x0e(AMUX_THM2)로 칩 온도를 읽는다. 실행 중에 채널을 붙여 읽으니 418도 = 핀이 약 0V. 칩이 꺼져 있으면 온도를 내보내지 않으며, 순정도 `SMB_EN`이 꺼져 있으면 값이 없다고 처리한다
- PM8150B의 SMB_EN 명령 0x1648 = 00 (꺼짐), 0x1690 = 02
- 드라이버에 온도(`temp`)를 넣음: `SMB_EN`이 켜졌을 때만 값을 준다. 채널은 `*-otg3-pps.dtb`에 연결됨

## SMB_EN 대기 시험 (2026-12-25)

smben-test/tb371fc_smben_test.ko 가 PM8150B 0x1690 bit4 와 0x1648 bit0 을 최대 60초 켰다가 되돌린다.
스위처가 켜지거나 칩이 응답하지 않으면 바로 되돌린다.

| | 끔 | 대기 |
|---|---|---|
| 0x2641 MODE_STATUS | 08 | 88 (SMB_EN) |
| 0x2610 INT_RT_STS | 30 | 10 (USB 저전압 풀림) |
| 0x2643 OFF_VIN | 03 | 01 |
| 0x2631 SWITCH_EN | 00 | 00 |
| PM8150B 0x160a | 0f | 07 |
| 온도 핀(ADC 0x0e) | 0 V | 0 V (온도 무효) |

## 보호 기능 (2026-12-25 11:24 태블릿에 설치, 칩은 켜지 않음)

켜려면 allow_enable=1, `*-otg3-pps.dtb`( qcom,main-charger, qcom,pd-source), PPS 계약이 모두 필요하다. 빌드 때는 충전 드라이버의 Module.symvers를 KBUILD_EXTRA_SYMBOLS로 넘길 것.

켜져 있는 동안 0.2초마다(배터리는 1초마다) 확인하고, 하나라도 걸리면 끈다: SMB_EN이 꺼짐(뽑힘, PD 재설정), PPS 아님, 입력이 배터리의 2배보다 0.05~1.0V 높은 범위를 벗어남, 칩의 고장 표시, 스위칭 시작 1초 뒤에도 칩 온도가 안 나옴, 칩 90도 초과, 배터리 4.35V/4.5A/85%, 배터리 온도 15~40도 밖, 제어 프로그램이 5초 동안 조용함, 절전.

전압 조절은 pad-cp-policy(rootfs/overlay/usr/local/bin). 모의 시험은 tools/cp-policy-test/test_policy.py(실물이 아니라 간단한 모델).
