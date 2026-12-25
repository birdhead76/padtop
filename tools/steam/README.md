# TB371FC(스냅드래곤 870, 메인라인 리눅스)에서 Steam

2026-12-25, Ubuntu 26.04 arm64, 커널 7.3.0에서 확인. 풋볼 매니저 2018(리눅스 x86-64판)이 실행됨(사용자 확인).

1. `sudo apt install curl xxhash squashfs-tools libgtk2.0-0t64`
2. `python3 -I install-steam.py /data/steam`: Valve의 arm64 전용 Steam을 공식 서버에서 받아 sha256을 확인하고 풀기
3. `sh install-fex-rootfs.sh /data/steam/fex-rootfs`: x86 게임용 우분투 파일(1.9GB)
4. `steam-pad`(`rootfs/overlay/usr/local/bin`)로 실행. 게임은 `/data/steam/game`에 저장됨

겪은 문제
- 스냅판 Steam은 이 커널에 AppArmor와 squashfs xz가 없어 쓰지 못함
- `Steam data link does not exist`: `~/.steam/steam` 링크가 없을 때. 2번 스크립트가 만듦
- 종료 코드 42: 업데이트 뒤 다시 켜 달라는 신호. `steam-pad`가 처리함
- `Play` 뒤 바로 꺼짐, 기록에 `RootFS path doesn't exist`: 3번으로 해결

참고: https://codeberg.org/krosylight/arch-linux-aarch64-notes/wiki/Setting-up-Steam-linuxarm64
Steam과 게임 파일은 저장소에 올리지 말 것(스크립트만 공개).
