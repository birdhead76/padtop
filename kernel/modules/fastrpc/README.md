# fastrpc 수정 모듈 (센서 칩이 재시작할 때 커널 메모리가 망가지는 버그)

- `fastrpc.c` = 리눅스 v7.3.10의 `drivers/misc/fastrpc.c` + [cyjin-yl/tb371fc-mainline](https://github.com/cyjin-yl/tb371fc-mainline)의 패치 0051, 0052(커밋 130a12e0) + 아래 검사
- **7.3.10 원본을 그대로 쓰면 안 됩니다.** 이 기기의 장치 트리에서 `adsp-rpc-remote-heap`이 `reusable`이라, 그 메모리를 ADSP에 넘기면 CPU가 굳습니다. 그래서 `reusable`이면 넘기지 않게 했습니다
- 빌드와 서명은 `kernel/build.sh`가 합니다
