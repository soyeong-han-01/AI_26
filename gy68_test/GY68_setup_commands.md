# GY-68 실행 세팅 — 다른 Jetson Orin Nano에서 실행

기존 젯슨에서 성공한 순서대로 정리한 실행 기록이다. 다른 젯슨에 같은 소스 코드를 복사해서 사용한다. 아래 명령은 기존과 같은 핀 연결 및 I²C 7번 버스를 기준으로 한다.

## 1. 센서 연결

젯슨 전원을 끄고 연결한다. 숫자는 40핀 헤더의 물리 핀 번호다.

| GY-68 | Jetson Orin Nano |
|---|---|
| VCC | 1번 — 3.3V |
| GND | 6번 — GND |
| SDA | 3번 — SDA |
| SCL | 5번 — SCL |

연결을 확인하고 전원을 켠다.

## 2. 커널과 Jetson Linux 버전 확인

```bash
uname -r
cat /etc/nv_tegra_release
```

기존 보드 결과:

```text
5.15.199-tegra
# R36 (release), REVISION: 5.2, GCID: 46426093, BOARD: generic, EABI: aarch64, DATE: Thu Jul 16 18:56:22 UTC 2026
# KERNEL_VARIANT: oot
TARGET_USERSPACE_LIB_DIR=nvidia
TARGET_USERSPACE_LIB_DIR_PATH=usr/lib/aarch64-linux-gnu/nvidia
```

새 보드에서 버전이 다르면 새 보드의 커널 빌드 환경에 맞춰 다시 빌드한다.

## 3. I²C 도구 설치

```bash
sudo apt update
sudo apt install i2c-tools
```

기존 보드에서는 이미 설치되어 있었다.

```text
i2c-tools is already the newest version (4.3-2build1).
```

## 4. I²C 버스 목록 확인

```bash
i2cdetect -l
```

기존 보드 결과:

```text
i2c-0   i2c   3160000.i2c            I2C adapter
i2c-1   i2c   c240000.i2c            I2C adapter
i2c-2   i2c   3180000.i2c            I2C adapter
i2c-4   i2c   Tegra BPMP I2C adapter I2C adapter
i2c-5   i2c   31b0000.i2c            I2C adapter
i2c-7   i2c   c250000.i2c            I2C adapter
i2c-9   i2c   NVIDIA SOC i2c adapter 0 I2C adapter
```

이번 센서 연결은 **7번 버스**를 사용했다. 새 보드에서 같은 버스를 사용할 수 있는지 확인한다.

## 5. 센서 응답 확인

드라이버를 로드하기 전에 실행한다.

```bash
sudo i2cdetect -r -y 7 0x77 0x77
```

기존 보드에서 `0x77` 위치에 **`77`**이 표시됐다.

처음에 `-r` 없이 검사했을 때는 아래 경고와 함께 검사가 생략됐으므로, 위 명령처럼 `-r`을 사용했다.

```text
Warning: Can't use SMBus Quick Write command, will skip some addresses
```

## 6. 센서 식별값 확인

```bash
sudo i2cget -y 7 0x77 0xd0 b
```

확인한 결과:

```text
0x55
```

주소 `0x77`의 센서가 응답하고 BMP180 식별값과 일치하는 것을 확인했다. 응답이나 식별값이 다르면 다음 단계 전에 연결을 확인한다. 이미 드라이버가 해당 주소를 점유하고 있다면 강제로 읽지 않는다.

## 7. 커널 빌드용 Makefile 확인

```bash
ls /lib/modules/$(uname -r)/build/Makefile
```

기존 보드 결과:

```text
/lib/modules/5.15.199-tegra/build/Makefile
```

파일이 없으면 새 보드의 커널에 맞는 빌드 환경부터 준비한다.

## 8. 소스 파일 복사

새 젯슨의 `~/work/gy68_test` 폴더에 아래 파일 5개를 넣는다. 이전 보드에서 만든 `.ko`를 사용하는 대신 새 보드에서 소스를 빌드한다.

```text
devtest.c
apptest.c
my_ioctl.h
bmp180_calc.h
Makefile
```

폴더가 없으면 만든다.

```bash
mkdir -p ~/work/gy68_test
```

파일을 복사한 다음 해당 폴더로 이동한다.

```bash
cd ~/work/gy68_test
```

## 9. 빌드

```bash
make
```

기존 보드에서는 오류 없이 완료되어 `devtest.ko`와 `apptest`가 생성됐다. 로그에서 확인한 주요 줄:

```text
LD [M]  /home/aidl/work/gy68_test/devtest.ko
aarch64-linux-gnu-gcc -Wall -o apptest apptest.c
```

컴파일러 패키지 버전 차이 경고가 있었지만 빌드는 성공했다. 새 보드에서 오류가 나오면 해결한 뒤 다음 단계로 진행한다.

## 10. 커널 모듈 로드

```bash
sudo insmod devtest.ko
sudo dmesg | tail -n 20
```

기존 보드에서 확인한 성공 로그:

```text
devtest: GY68 ready, bus=7 addr=0x77 ID=0x55 major=120 minor=0
```

기존 `devtest`가 올라가 있다면 이전 실습 프로그램을 종료하고 `sudo rmmod devtest`로 내린 다음 새 모듈을 로드한다. 팀원의 모듈과 이름 또는 메이저 번호 `120`이 겹치면 먼저 충돌을 정리한다.

## 11. 장치 파일 확인·생성

```bash
ls -l /dev/mydev
```

기존 보드에서는 파일이 없었다.

```text
ls: cannot access '/dev/mydev': No such file or directory
```

따라서 아래 명령으로 생성했다. 새 보드에서도 **파일이 없을 때만** 실행한다.

```bash
sudo mknod /dev/mydev c 120 0
```

이미 파일이 있다면 문자 장치이고 장치번호가 `120, 0`인지 확인한다.

## 12. 측정 프로그램 실행

```bash
sudo ./apptest
```

기존 보드에서 실제 출력된 결과:

```text
Temperature: 25.6 C
Pressure   : 102093 Pa (1020.93 hPa)
```

새 보드에서도 온도와 기압이 출력되면 실행 확인 완료다. 측정 수치는 환경에 따라 달라진다.

> 기존 작업에서는 Python 가상환경을 활성화했지만, 이 작업은 C 프로그램과 커널 모듈이므로 가상환경 활성화는 필요하지 않다.
