# qcom_pm8150b_charger (9V USB PD 추가)

- 소스는 `kernel/linux/drivers/power/supply/qcom_pm8150b_charger.c`와 같다. 패치: `kernel/patches/26-pm8150b-charger-9v-usb-pd.patch`
- 장치 트리에 `qcom,pd-source`가 있을 때만 9V 기능이 켜진다. 없으면 이전과 같이 5V, 2A
- 9V 계약 + 배터리 15~40도: 3A. 그 밖에는 2A. 0도 미만, 45도 초과는 충전 중지(이전과 같음)
- **순서: 이 모듈을 먼저 넣고 9V 장치 트리(`*-otg3-9v*.dtb`, `*-otg3-pps.dtb`)를 쓸 것.** 원래 모듈에 9V 장치 트리면 9V를 과전압으로 보고 충전이 안 된다
- 빌드와 서명은 `kernel/build.sh`가 한다

## PPS와 SMB1396 (2026-12-25 11:24 태블릿에 설치, 칩은 켜지 않음)

- 9V만 지원하던 이전 모듈은 충전기 종류가 정확히 PD일 때만 9V를 받는다. PPS가 되는 충전기는 PD_PPS로 나와서 9V가 과전압이 되어 충전이 안 될 수 있다(코드로 확인, 실물 미확인). 새 모듈에서 고침
- PPS 계약이면 7~11V를 9V처럼 받는다
- pm8150b_charger_select_cp(): 자기 입력을 500mA로 낮추고 SMB_EN을 SMB1396에 넘긴다. PPS가 아니거나 충전 정지, 배터리 온도가 범위를 벗어나면 스스로 거둔다
- 바뀐 내용은 pps-and-charge-pump.diff
