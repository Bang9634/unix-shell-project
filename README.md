# unix-shell-project
오픈소스 프로젝트 수업의 팀프로젝트 과제.

## 빌드와 실행

Ubuntu에서 C 컴파일러와 GNU Make를 사용합니다.

```sh
make
./simplesh
```

표준 입력을 파일에서 읽을 때는 `./simplesh < script.txt`로 실행합니다.
교재 예제처럼 외부 명령은 `fork()`와 `execvp()`로 실행합니다.
`src/commands/`의 사용자 구현 명령을 우선 실행합니다. 각 명령 파일은
`include/shell.h`에 정의된 형식의 `cmd_<파일명>`을 등록합니다.
