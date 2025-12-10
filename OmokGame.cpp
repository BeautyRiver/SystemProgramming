#include "OmokGame.h"

OmokGame::OmokGame(HWND hwnd) : m_hWnd(hwnd) {
	m_hPipe = INVALID_HANDLE_VALUE;
	m_CurrentPlayer = 1; // 흑돌 선공
	m_IsServer = FALSE;

	for (int i = 0; i < BOARD_SIZE; i++)
		for (int j = 0; j < BOARD_SIZE; j++)
			m_Board[i][j] = 0; // 빈칸으로 초기화

	InitializeCriticalSection(&m_cs);
}

OmokGame::~OmokGame() {
	DeleteCriticalSection(&m_cs); // 동기화 객체 해제
	if (m_hPipe != INVALID_HANDLE_VALUE) {
		CloseHandle(m_hPipe); // 파이프 핸들 닫기
	}
}

void OmokGame::OnPaint(HDC hdc) {
	// 1. 배경 및 선 그리기
	RECT rectClient;
	GetClientRect(m_hWnd, &rectClient);
	HBRUSH hBrushBoard = CreateSolidBrush(RGB(245, 222, 179)); // 연한 갈색 브러시
	FillRect(hdc, &rectClient, hBrushBoard);
	DeleteObject(hBrushBoard); // 브러시 삭제

	// 2. 바둑판 그리기
	for (int i = 0; i < BOARD_SIZE; ++i) {
		// 가로선
		MoveToEx(hdc, OFFSET, OFFSET + i * CELL_SIZE, NULL);
		LineTo(hdc, OFFSET + (BOARD_SIZE - 1) * CELL_SIZE, OFFSET + i * CELL_SIZE);

		// 세로선
		MoveToEx(hdc, OFFSET + i * CELL_SIZE, OFFSET, NULL);
		LineTo(hdc, OFFSET + i * CELL_SIZE, OFFSET + (BOARD_SIZE - 1) * CELL_SIZE);
	}

	// 3. 바둑돌 그리기
	EnterCriticalSection(&m_cs);
	for (int row = 0; row < BOARD_SIZE; ++row) {
		for (int col = 0; col < BOARD_SIZE; ++col) {
			if (m_Board[row][col] != 0) {
				int centerX = OFFSET + col * CELL_SIZE;
				int centerY = OFFSET + row * CELL_SIZE;
				int radius = CELL_SIZE / 2 - 2; // 돌의 반지름

				HBRUSH hBrushStone;
				if (m_Board[row][col] == 1) { // 흑돌
					hBrushStone = CreateSolidBrush(RGB(0, 0, 0));
				}
				else { // 백돌
					hBrushStone = CreateSolidBrush(RGB(255, 255, 255));
				}
				SelectObject(hdc, hBrushStone);
				// 원 그리기 (좌상단, 우하단 좌표)
				Ellipse(hdc, centerX - radius, centerY - radius,
					centerX + radius, centerY + radius);

				DeleteObject(hBrushStone);
			}
		}
	}
	LeaveCriticalSection(&m_cs);
}

void OmokGame::OnClick(int x, int y)
{
    // 내 턴이 아니면 무시
    if (m_IsServer && m_CurrentPlayer != 1) return;
    if (!m_IsServer && m_CurrentPlayer != 2) return;

    // 좌표 변환
    int c = (x - OFFSET + CELL_SIZE / 2) / CELL_SIZE;
    int r = (y - OFFSET + CELL_SIZE / 2) / CELL_SIZE;

    if (r < 0 || r >= BOARD_SIZE || c < 0 || c >= BOARD_SIZE) return;

    // ★ 동기화 시작
    EnterCriticalSection(&m_cs);

    if (m_Board[r][c] == 0)
    {
        // 1. 착수
        m_Board[r][c] = m_CurrentPlayer;

        // 2. 전송 (파이프가 연결되어 있다면)
        if (m_hPipe != INVALID_HANDLE_VALUE) {
            Packet pkt = { r, c };
            DWORD dwWritten;
            WriteFile(m_hPipe, &pkt, sizeof(Packet), &dwWritten, NULL);
        }

        // 3. 승리 체크 & 턴 넘기기
        if (CheckWin(r, c, m_CurrentPlayer)) {
            MessageBox(m_hWnd, L"승리했습니다!", L"게임 종료", MB_OK);
        }
        m_CurrentPlayer = 3 - m_CurrentPlayer;

        // 화면 갱신
        InvalidateRect(m_hWnd, NULL, TRUE);
    }

    LeaveCriticalSection(&m_cs);
}

// 승리 판정 로직
BOOL OmokGame::CheckWin(int r, int c, int player)
{
    int dir[4][2] = { {0, 1}, {1, 0}, {1, 1}, {1, -1} };
    for (int i = 0; i < 4; ++i) {
        int count = 1;
        for (int k = 1; k < 5; ++k) {
            int nr = r + dir[i][0] * k;
            int nc = c + dir[i][1] * k;
            if (nr < 0 || nr >= BOARD_SIZE || nc < 0 || nc >= BOARD_SIZE || m_Board[nr][nc] != player) break;
            count++;
        }
        for (int k = 1; k < 5; ++k) {
            int nr = r - dir[i][0] * k;
            int nc = c - dir[i][1] * k;
            if (nr < 0 || nr >= BOARD_SIZE || nc < 0 || nc >= BOARD_SIZE || m_Board[nr][nc] != player) break;
            count++;
        }
        if (count >= 5) {
            return TRUE;
        }
    }
    return FALSE;
}

// --- 네트워크 관련 ---

void OmokGame::StartServer()
{
    m_IsServer = TRUE;
    m_CurrentPlayer = 1; // 흑돌
    // 스레드 생성 (this 포인터를 넘겨줘야 static 함수에서 멤버 변수에 접근 가능)
    CreateThread(NULL, 0, CommThreadProc, (LPVOID)this, 0, NULL);
}

void OmokGame::ConnectToServer()
{
    m_IsServer = FALSE;
    m_CurrentPlayer = 1; // 흑돌 차례 (나는 백돌이니 대기)
    // 스레드 생성
    CreateThread(NULL, 0, CommThreadProc, (LPVOID)this, 0, NULL);
}

// [핵심] 통신 스레드 (static 함수)
DWORD WINAPI OmokGame::CommThreadProc(LPVOID lpParam)
{
    // void* 포인터를 OmokGame* 클래스 포인터로 변환해야 멤버 변수를 쓸 수 있음!
    OmokGame* pGame = (OmokGame*)lpParam;
    Packet pkt;
    DWORD dwRead;

    // 1. 연결 과정
    if (pGame->m_IsServer) {
        pGame->m_hPipe = CreateNamedPipe(L"\\\\.\\pipe\\OmokPipe", PIPE_ACCESS_DUPLEX, PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT, 1, 1024, 1024, NMPWAIT_USE_DEFAULT_WAIT, NULL);
        if (pGame->m_hPipe == INVALID_HANDLE_VALUE) return 0;
        ConnectNamedPipe(pGame->m_hPipe, NULL); // 대기
    }
    else {
        if (!WaitNamedPipe(L"\\\\.\\pipe\\OmokPipe", NMPWAIT_WAIT_FOREVER)) return 0;
        pGame->m_hPipe = CreateFile(L"\\\\.\\pipe\\OmokPipe", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (pGame->m_hPipe == INVALID_HANDLE_VALUE) return 0;
    }

    MessageBox(pGame->m_hWnd, L"연결되었습니다!", L"알림", MB_OK);

    // 2. 데이터 수신 루프
    while (true)
    {
        if (!ReadFile(pGame->m_hPipe, &pkt, sizeof(Packet), &dwRead, NULL) || dwRead == 0) break;

        // ★ 동기화 (외부 클래스 포인터를 통해 접근)
        EnterCriticalSection(&pGame->m_cs);

        if (pGame->m_Board[pkt.r][pkt.c] == 0)
        {
            int opponent = (pGame->m_IsServer ? 2 : 1); // 상대방 돌
            pGame->m_Board[pkt.r][pkt.c] = opponent;

            if (pGame->CheckWin(pkt.r, pkt.c, opponent)) {
                MessageBox(pGame->m_hWnd, L"패배했습니다 ㅠㅠ", L"게임 종료", MB_OK);
            }
            // 턴 체인지
            pGame->m_CurrentPlayer = 3 - pGame->m_CurrentPlayer;
        }

        LeaveCriticalSection(&pGame->m_cs);
        InvalidateRect(pGame->m_hWnd, NULL, TRUE); // 화면 갱신
    }

    return 0;
}