#pragma once
#include <Windows.h>
#include <stdio.h>

#define BOARD_SIZE 19   // 오목판 크기
#define CELL_SIZE 30    // 셀 크기
#define OFFSET 40       // 오목판 시작 위치 오프셋

struct Packet  {
	int r;
	int c;
};

class OmokGame {
public:

	HWND m_hWnd;							// 메인 윈도우 핸들
	int m_Board[BOARD_SIZE][BOARD_SIZE];	// 게임 상태 배열 (0: 빈칸, 1: 흑돌, 2: 백돌)
	int m_CurrentPlayer;					// 현재 플레이어 (1: 흑돌, 2: 백돌)

	HANDLE m_hPipe;							// 파이프 핸들
	BOOL m_IsServer;						// 서버 여부
	CRITICAL_SECTION m_cs;		// 동기화 객체


	OmokGame(HWND hwnd); // 생성자
	~OmokGame(); // 소멸자

	// 메인에서 호출할 핵심 함수들
	void OnPaint(HDC hdc);			// 그리기	
	void OnClick(int x, int y);		// 마우스 클릭 처리

	// 네트워크 관련 함수
	void StartServer();				// 서버 시작	
	void ConnectToServer();			// 접속

	static DWORD WINAPI CommThreadProc(LPVOID lpParam); // 통신 스레드 함수

private:
	BOOL CheckWin(int r, int c, int player); // 승리 판정
	void DrawBoard(HDC hdc);							// 바둑판 그리기		
};

