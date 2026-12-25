# PadTop 설치 순서

[English](INSTALL.md)

한 대에서만 확인했습니다: TB371FC 중국 내수판, ZUI 16.0.474, 활성 슬롯 `_b`, Tianma 패널, "QS" 스피커. 다르면 쓰기 전에 멈추고 비교하세요.

**태블릿에 쓰는 곳은 `recovery_b` 하나뿐입니다.** 우분투는 microSD에 있고 안드로이드는 그대로 남습니다. 내부 저장소까지 리눅스에 쓰는 것은 선택이며(8번), 이때 안드로이드 데이터가 지워집니다.

준비물: x86-64 리눅스 PC(Ubuntu 24.04 이상, 4번에 약 40GB 필요), **데이터가 되는** USB 케이블, 16GB 이상 microSD, USB 카드 리더.

## 1. 시작하기 전에

1. ZUI를 업데이트하지 마세요. 업데이트 앱 끄기: `adb shell pm disable-user --user 0 com.lenovo.ota`
2. 블루투스 주소를 적어 두세요(설정 > 태블릿 정보 > 상태).
3. 슬롯 확인: `adb shell getprop ro.boot.slot_suffix`. 이 글은 `_b` 기준입니다.

## 2. EDL로 전체 백업

부트로더가 잠긴 상태에서도 읽을 수 있습니다. 단, 잠긴 동안에는 쓰기를 거부하는 것으로 보여, 복구는 잠금 해제 뒤에만 될 수 있습니다.

1. [bkerler/edl](https://github.com/bkerler/edl)을 설치하고, TB371FC 순정 패키지에서 SM8250용 loader(`prog_firehose_ddr.elf`)를 구합니다.
2. `sudo systemctl stop ModemManager` 뒤 `adb reboot edl`
3. 먼저 읽기만 시험: `edl printgpt --memory=ufs --loader=LOADER`
4. `python3 -I tools/backup_edl.py /경로/edl LOADER backup` (userdata 제외 약 15GB, 크기와 해시 확인)
5. 빠져나오기: `edl reset --resetmode=reset --loader=LOADER`

백업에는 시리얼과 보정값이 들어 있습니다. 잘 보관하고 절대 공개하지 마세요.

## 3. 부트로더 잠금 해제

**태블릿이 초기화됩니다.** <https://www.zui.com/iunlock>에서 `Lenovo平板`을 골라 자기 시리얼의 `sn.img`를 신청합니다(Gmail이 아닌 메일로 성공, 하루 신청 한도 있음).

```
adb reboot bootloader
fastboot flash unlock sn.img
fastboot getvar unlocked
```

`Can't load Android system`이 나오면 `Factory data reset`을 고릅니다. 업데이트 앱을 다시 끄세요. **다시 잠그지 마세요.**

## 4. 빌드

필요한 패키지와 명령은 [INSTALL.md의 4번](INSTALL.md#4-build)과 같습니다. 순서는 커널 받기 → 커널 빌드 → 내 백업에서 펌웨어 꺼내기 → 프로그램 소스 받기 → 프로그램 빌드 → 부팅 이미지 → 우분투 이미지입니다.

로그인 이름은 `pad`, 비밀번호는 무작위로 만들어져 `rootfs/login.txt`에 저장됩니다. 화면은 자동으로 로그인됩니다. 바꾸려면 빌드 전에 `rootfs/overlay/etc/gdm3/custom.conf`를 고치세요.

## 5. microSD

`sudo rootfs/install-sd.sh /dev/sdX`가 카드를 지우고 이미지를 쓴 뒤 다시 읽어 비교합니다. 카드를 태블릿에 꽂습니다.

## 6. 부팅 이미지 쓰기

```
adb reboot bootloader
for i in $(seq 50); do fastboot getvar unlocked || break; done   # 연결이 안정적인지 확인
fastboot stage padtop-recovery_b.img                             # 메모리로만 전송. 3번 반복
fastboot flash recovery_b padtop-recovery_b.img
fastboot reboot recovery
```

앞의 두 단계가 한 번이라도 실패하면 쓰지 말고 케이블이나 포트를 바꾸세요.

## 7. 첫 부팅

- 1분쯤 뒤 바탕화면이 나옵니다. USB로 연결하면 `ssh pad@192.168.77.1`
- SSH가 비밀번호 로그인을 받으므로 **비밀번호를 꼭 바꾸세요**(`passwd`)
- 리눅스에서 fastboot으로 가기: `systemctl reboot --reboot-argument=bootloader`

## 8. 선택: 내부 저장소도 리눅스로 쓰기

**안드로이드 사용자 데이터가 지워집니다.** `userdata` 파티션만 쓰세요. 명령은 [INSTALL.md의 8번](INSTALL.md#8-optional-use-the-internal-storage-for-linux)에 있습니다.

## 9. 되돌리기

- 화면이 안 나오면: USB를 빼고 전원+볼륨 아래 12초 → 볼륨 위+전원으로 `START` 화면 → USB를 꽂고 이전 이미지를 다시 씁니다. USB를 꽂은 채 볼륨 위를 누르면 EDL로 들어갑니다.
- 순정 리커버리: **자기 백업**의 `lun0/recovery_b.bin`을 `recovery_b`에 씁니다. 8번을 했다면 안드로이드 공장 초기화도 필요합니다. 저희는 해 본 적이 없습니다.

## 어디까지 확인했나

빌드 PC의 빈 폴더에서 이 저장소만으로 해 봤습니다. 커널 소스는 저희 태블릿의 것과 완전히 같고, 펌웨어 추출 결과도 모든 파일이 같습니다. `tools/build-all.sh`와 `rootfs/build.sh`도 끝까지 돌아 우분투 이미지가 만들어졌고, 나중에 더한 것을 빼면 패키지와 설정이 저희 것과 같습니다. 64스레드 PC에서 각각 약 1시간 40분, 50분 걸렸습니다(대부분 arm64 흉내 내기). 이 시험으로 만든 이미지로 태블릿을 켜 보지는 않았습니다. **이 글로 두 번째 태블릿에 설치해 본 사람은 아직 없습니다.** 저희 태블릿과 다른 점은 두 가지입니다. 카메라 색 보정표가 빠져 있어 색이 덜 정확하고(특히 전면), 얼굴 잠금 해제([pad-face](https://github.com/birdhead76/pad-face))는 따로 설치합니다.
