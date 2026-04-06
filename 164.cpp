/*******************************************************
 * CTIS164 HW2 - Hit the Target (Rocket vs Stars)
 * Name Surname : Dilek Avcı
 * Student No   : 22303706
 *
 * Controls:
 *  F1   : Start / Restart (30 seconds)
 *  ESC  : Pause / Resume
 *  SPACE: Fire (can fire while moving)
 *  <- ->: Move rocket (hold for continuous move)
 *  Q    : Quit
 *******************************************************/

#define _CRT_SECURE_NO_WARNINGS 1

#include <GL/glut.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>

#define WINDOW_WIDTH   1280
#define WINDOW_HEIGHT   960

#define TIMER_PERIOD      20
#define TIMER_ON           1

#define PI  3.14159265358f
#define MAX_SHOTS   20
#define MAX_STARS    5
#define STR_SIZE 1024

#define STOPPED   0
#define RUNNING   1
#define PAUSED    2
#define FINISHED  3

int gameState = STOPPED;

int winWidth = WINDOW_WIDTH;
int winHeight = WINDOW_HEIGHT;

// Layout bounds
float gxL, gxR, gyB, gyT; // gaming
float pxL, pxR, pyB, pyT; // right
float sbL, sbR, sbB, sbT; // scoreboard
float kyL, kyR, kyB, kyT; // keys

void updateLayout() {
	float halfW = winWidth / 2.0;
	float halfH = winHeight / 2.0;

	float gamingW = winWidth * 0.70;

	gxL = -halfW;
	gxR = -halfW + gamingW;
	gyB = -halfH;
	gyT = halfH;

	pxL = gxR;
	pxR = halfW;
	pyB = -halfH;
	pyT = halfH;

	float sbH = winHeight * 0.55;
	sbL = pxL; sbR = pxR;
	sbT = pyT; sbB = pyT - sbH;

	kyL = pxL; kyR = pxR;
	kyB = pyB; kyT = sbB;
}

typedef struct { float x, y; } point_t;

typedef struct {
	point_t pos;
	float w, h;
} rocket_t;

typedef struct {
	point_t pos;
	float vy;
	float r;
	int active;
} shot_t;

typedef struct {
	point_t center;
	float radius;   // collision radius / outer star size
	float vx;
	float spin;     // rotation for drawing
	unsigned char r, g, b; // RANDOM STAR COLOR
	int active;
} star_t;

rocket_t rocket;
shot_t shots[MAX_SHOTS];
star_t stars[MAX_STARS];

int spacebar = 0;
int shot_cooldown = 0;
#define SHOT_RATE 6

int score = 0;
int lastPoint = 0;

float timeLeft = 30.0;
int flameTick = 0;

// Hold-to-move support (NO [256])
int leftDown = 0;
int rightDown = 0;

const float ROCKET_SPEED = 14.0;

// ---------- Helpers ----------
void vprint(int x, int y, void* font, const char* string, ...) {
	va_list ap;
	va_start(ap, string);
	char str[STR_SIZE];
	vsprintf_s(str, STR_SIZE, string, ap);
	va_end(ap);

	glRasterPos2f((float)x, (float)y);
	int len = (int)strlen(str);
	for (int i = 0; i < len; i++)
		glutBitmapCharacter(font, str[i]);
}

// circlef: sizin istediğiniz “circle” fonksiyonunun değişken mantığına benzer
void circlef(float x, float y, float r) {
	float angle;
	glBegin(GL_POLYGON);
	for (int i = 0; i < 100; i++) {
		angle = 2 * PI * i / 100.0f;
		glVertex2f(x + r * cosf(angle), y + r * sinf(angle));
	}
	glEnd();
}

void drawPanelRect(float L, float R, float B, float T) {
	glBegin(GL_LINE_LOOP);
	glVertex2f(L, B); glVertex2f(L, T); glVertex2f(R, T); glVertex2f(R, B);
	glEnd();
}

/* STAR SHAPE: filled star (includes inner pentagon) using ear clipping */
void starPolygon(float cx, float cy, float outerR, float innerR, float rotRad)
{
	float ox[5], oy[5];   // outer tips
	float ix[5], iy[5];   // inner corners

	// Build points:
	// outer angles: rot + k*72°
	// inner angles: rot + 36° + k*72°
	for (int k = 0; k < 5; k++) {
		float aO = rotRad + k * (2.0 * PI / 5.0);          // 72°
		float aI = rotRad + (PI / 5.0) + k * (2.0 * PI / 5.0); // 36° shift

		ox[k] = cx + outerR * cosf(aO);
		oy[k] = cy + outerR * sinf(aO);

		ix[k] = cx + innerR * cosf(aI);
		iy[k] = cy + innerR * sinf(aI);
	}

	// 1) Draw 5 triangles (the star arms)
	glBegin(GL_TRIANGLES);
	for (int k = 0; k < 5; k++) {
		int prev = (k + 4) % 5;   // inner point on left side of this arm
		int next = (k + 1) % 5;   // inner point on right side of this arm

		// Triangle: inner-left -> outer-tip -> inner-right
		glVertex2f(ix[prev], iy[prev]);
		glVertex2f(ox[k], oy[k]);
		glVertex2f(ix[next], iy[next]);
	}
	glEnd();

	// 2) Fill the inner pentagon (connect inner points in order)
	glBegin(GL_POLYGON);
	for (int k = 0; k < 5; k++)
		glVertex2f(ix[k], iy[k]);
	glEnd();
}


// ---------- Game reset ----------
void resetRocket() {
	rocket.w = 70;
	rocket.h = 120;
	rocket.pos.x = (gxL + gxR) / 2.0;
	rocket.pos.y = gyB + rocket.h / 2.0 + 35;
}

void resetShots() {
	for (int i = 0; i < MAX_SHOTS; i++)
		shots[i].active = 0;
}

int findAvailableShot() {
	for (int i = 0; i < MAX_SHOTS; i++)
		if (!shots[i].active) return i;
	return -1;
}

void resetStar(int i) {
	float upperBandB = gyB + (gyT - gyB) * 0.58;
	float upperBandT = gyT - 70.0;

	stars[i].radius = 24.0 + ((float)rand() / RAND_MAX) * 8.0;
	stars[i].center.x = gxL - stars[i].radius - 10.0;
	stars[i].center.y = upperBandB + ((float)rand() / RAND_MAX) * (upperBandT - upperBandB);

	stars[i].vx = 3.0f + ((float)rand() / RAND_MAX) * 5.0;
	stars[i].spin = ((float)rand() / RAND_MAX) * 2.0 * PI;

	// Use int instead of unsigned char for RGB values
	stars[i].r = (int)(100 + rand() % 156); // Ensure the range is between 100 and 255
	stars[i].g = (int)(100 + rand() % 156); // Ensure the range is between 100 and 255
	stars[i].b = (int)(100 + rand() % 156); // Ensure the range is between 100 and 255

	stars[i].active = 1;
}


void resetStars() {
	for (int i = 0; i < MAX_STARS; i++)
		resetStar(i);
}

void startNewGame() {
	score = 0;
	lastPoint = 0;
	timeLeft = 30.0f;
	spacebar = 0;
	shot_cooldown = 0;
	flameTick = 0;

	leftDown = 0;
	rightDown = 0;

	resetRocket();
	resetShots();
	resetStars();

	gameState = RUNNING;
}

int scoreFromDistance(float d, float R) {
	float t = d / R;
	if (t <= 0.20) return 5;
	if (t <= 0.40) return 4;
	if (t <= 0.60) return 3;
	if (t <= 0.80) return 2;
	if (t <= 1.00) return 1;
	return 0;
}

int testCollisionShotStar(const shot_t* sh, const star_t* st, float* outDist) {
	float dx = st->center.x - sh->pos.x;
	float dy = st->center.y - sh->pos.y;
	float d = sqrtf(dx * dx + dy * dy);
	if (outDist) *outDist = d;
	return d <= st->radius;
}

// ---------- Rocket movement ----------
void clampRocket() {
	float halfW = rocket.w / 2.0;
	if (rocket.pos.x - halfW < gxL + 12) rocket.pos.x = gxL + 12 + halfW;
	if (rocket.pos.x + halfW > gxR - 12) rocket.pos.x = gxR - 12 - halfW;
}

void moveRocketX(float dx) {
	rocket.pos.x += dx;
	clampRocket();
}

// ---------- Update ----------
void updateGame() {
	timeLeft -= (float)TIMER_PERIOD / 1000.0;
	if (timeLeft <= 0.0) {
		timeLeft = 0.0;
		gameState = FINISHED;
		return;
	}

	flameTick++;

	if (leftDown)  moveRocketX(-ROCKET_SPEED);
	if (rightDown) moveRocketX(ROCKET_SPEED);

	if (spacebar && shot_cooldown == 0) {
		int idx = findAvailableShot();
		if (idx != -1) {
			shots[idx].active = 1;
			shots[idx].r = 7.0;
			shots[idx].vy = 15.0;
			shots[idx].pos.x = rocket.pos.x;
			shots[idx].pos.y = rocket.pos.y + rocket.h / 2.0 + 12.0;
			shot_cooldown = SHOT_RATE;
		}
	}
	if (shot_cooldown > 0) shot_cooldown--;

	for (int i = 0; i < MAX_SHOTS; i++) {
		if (!shots[i].active) continue;
		shots[i].pos.y += shots[i].vy;
		if (shots[i].pos.y > gyT + 50.0f)
			shots[i].active = 0;
	}

	for (int i = 0; i < MAX_STARS; i++) {
		if (!stars[i].active) continue;

		stars[i].center.x += stars[i].vx;
		stars[i].spin += 0.03 + stars[i].vx * 0.002;

		if (stars[i].center.x + stars[i].radius >= gxR - 2.0) {
			resetStar(i);
		}
	}

	for (int i = 0; i < MAX_SHOTS; i++) {
		if (!shots[i].active) continue;
		for (int j = 0; j < MAX_STARS; j++) {
			if (!stars[j].active) continue;

			float d = 0.0;
			if (testCollisionShotStar(&shots[i], &stars[j], &d)) {
				int pts = scoreFromDistance(d, stars[j].radius);
				lastPoint = pts;
				score += pts;

				shots[i].active = 0;
				resetStar(j);
				break;
			}
		}
	}
}

// ---------- Draw: Rocket ----------
void drawRocket(const rocket_t* rk) {
	float x = rk->pos.x;
	float y = rk->pos.y;
	float w = rk->w;
	float h = rk->h;

	float bodyTop = y + h * 0.20;
	float bodyBot = y - h * 0.40;
	float bodyL = x - w * 0.26;
	float bodyR = x + w * 0.26;

	glColor3f(0.20, 0.75, 1.00);
	glBegin(GL_POLYGON);
	glVertex2f(bodyL, bodyBot);
	glVertex2f(bodyL, bodyTop);
	glVertex2f(bodyR, bodyTop);
	glVertex2f(bodyR, bodyBot);
	glEnd();

	glColor3f(0.15, 0.55, 0.85);
	circlef(x, bodyTop, w * 0.26);
	circlef(x, bodyBot, w * 0.26);

	glColor3f(1.00, 0.28, 0.28);
	glBegin(GL_TRIANGLES);
	glVertex2f(x - w * 0.26, bodyTop + w * 0.10);
	glVertex2f(x + w * 0.26, bodyTop + w * 0.10);
	glVertex2f(x, y + h * 0.55);
	glEnd();

	glColor3f(0.95, 0.25, 0.45);
	glBegin(GL_POLYGON);
	glVertex2f(x - w * 0.26, y - h * 0.10);
	glVertex2f(x - w * 0.55, y - h * 0.22);
	glVertex2f(x - w * 0.26, y - h * 0.30);
	glEnd();

	glBegin(GL_POLYGON);
	glVertex2f(x + w * 0.26, y - h * 0.10);
	glVertex2f(x + w * 0.55, y - h * 0.22);
	glVertex2f(x + w * 0.26, y - h * 0.30);
	glEnd();

	glColor3f(0.10, 0.15, 0.20);
	circlef(x, y + h * 0.05, w * 0.12);
	glColor3f(0.70, 0.85, 1.00);
	circlef(x - w * 0.03, y + h * 0.08, w * 0.06);

	glColor3f(0.85, 0.85, 0.90);
	glLineWidth(2);
	glBegin(GL_LINE_LOOP);
	for (int i = 0; i < 80; i++) {
		float a = 2.0 * PI * i / 80.0;
		glVertex2f(x + (w * 0.26) * cosf(a), bodyBot + (w * 0.26) * sinf(a));
	}
	glEnd();
	glLineWidth(1);

	float flameBaseY = bodyBot - w * 0.08;
	float flicker = (sinf(flameTick * 0.25) + 1.0) * 0.5;
	float flameLen1 = 26.0 + 16.0 * flicker;
	float flameLen2 = 18.0 + 10.0 * (1.0 - flicker);

	glColor3f(1.00, 0.60, 0.05);
	glBegin(GL_TRIANGLES);
	glVertex2f(x - w * 0.14, flameBaseY);
	glVertex2f(x + w * 0.14, flameBaseY);
	glVertex2f(x, flameBaseY - flameLen1);
	glEnd();

	glColor3f(1.00, 0.95, 0.40);
	glBegin(GL_TRIANGLES);
	glVertex2f(x - w * 0.08, flameBaseY);
	glVertex2f(x + w * 0.08, flameBaseY);
	glVertex2f(x, flameBaseY - flameLen2);
	glEnd();
}

// ---------- Draw: Stars ----------
void drawStar(const star_t* st) {
	if (!st->active) return;

	float outer = st->radius;
	if (st->center.x - outer < gxL - 5.0) return;
	if (st->center.x + outer > gxR + 1.0) return;

	glColor3ub(st->r, st->g, st->b);

	float inner = outer * 0.45;
	float rot = st->spin;
	starPolygon(st->center.x, st->center.y, outer, inner, rot);
}

void drawShots() {
	glColor3f(1, 1, 1);
	for (int i = 0; i < MAX_SHOTS; i++) {
		if (!shots[i].active) continue;
		circlef(shots[i].pos.x, shots[i].pos.y, shots[i].r);
	}
}

// ---------- Display ----------
void drawAreas() {
	glColor3f(0.6f, 0.6f, 0.6f);
	glLineWidth(2);

	drawPanelRect(-winWidth / 2.0f, winWidth / 2.0f, -winHeight / 2.0f, winHeight / 2.0f);
	drawPanelRect(gxL, gxR, gyB, gyT);

	drawPanelRect(pxL, pxR, pyB, pyT);

	glBegin(GL_LINES);
	glVertex2f(pxL, sbB);
	glVertex2f(pxR, sbB);
	glEnd();

	glLineWidth(1);
}

void drawScoreboard() {
	glColor3f(1, 1, 1);
	int x0 = (int)sbL + 20;
	int y0 = (int)sbT - 40;

	vprint(x0, y0, GLUT_BITMAP_9_BY_15, "SCOREBOARD");
	vprint(x0, y0 - 40, GLUT_BITMAP_9_BY_15, "Score     : %d", score);
	vprint(x0, y0 - 70, GLUT_BITMAP_9_BY_15, "Last Point: %d", lastPoint);
	vprint(x0, y0 - 100, GLUT_BITMAP_9_BY_15, "Time Left : %.1f", timeLeft);

	const char* st =
		(gameState == STOPPED) ? "STOPPED" :
		(gameState == RUNNING) ? "RUNNING" :
		(gameState == PAUSED) ? "PAUSED" :
		"FINISHED";
	vprint(x0, y0 - 140, GLUT_BITMAP_9_BY_15, "State     : %s", st);
}

void drawKeysPanel() {
	glColor3f(1, 1, 1);
	int x0 = (int)kyL + 20;
	int y0 = (int)kyT - 40;

	vprint(x0, y0, GLUT_BITMAP_9_BY_15, "GAME KEYS");
	vprint(x0, y0 - 35, GLUT_BITMAP_9_BY_15, "F1    : Start / Restart");
	vprint(x0, y0 - 60, GLUT_BITMAP_9_BY_15, "ESC   : Pause / Resume");
	vprint(x0, y0 - 85, GLUT_BITMAP_9_BY_15, "SPACE : Fire (while moving)");
	vprint(x0, y0 - 110, GLUT_BITMAP_9_BY_15, "<- -> : Move Rocket (hold)");
	vprint(x0, y0 - 145, GLUT_BITMAP_9_BY_15, "Q     : Quit");
}

void drawGamingArea() {
	glColor3f(0.05f, 0.06f, 0.10f);
	glBegin(GL_POLYGON);
	glVertex2f(gxL, gyB);
	glVertex2f(gxL, gyT);
	glVertex2f(gxR, gyT);
	glVertex2f(gxR, gyB);
	glEnd();

	for (int i = 0; i < MAX_STARS; i++)
		drawStar(&stars[i]);

	drawShots();
	drawRocket(&rocket);

	glColor3f(1, 1, 1);
	if (gameState == STOPPED) {
		vprint((int)(gxL + 30), (int)(gyT - 50), GLUT_BITMAP_9_BY_15, "Press F1 to START");
	}
	else if (gameState == PAUSED) {
		vprint((int)(gxL + 30), (int)(gyT - 50), GLUT_BITMAP_9_BY_15, "PAUSED - Press ESC to Resume");
	}
	else if (gameState == FINISHED) {
		vprint((int)(gxL + 30), (int)(gyT - 50), GLUT_BITMAP_9_BY_15, "TIME'S UP! Press F1 to Restart");
	}
}

void display() {
	glClearColor(0, 0, 0, 0);
	glClear(GL_COLOR_BUFFER_BIT);

	updateLayout();

	drawAreas();
	drawGamingArea();
	drawScoreboard();
	drawKeysPanel();

	glutSwapBuffers();
}

// ---------- Input ----------
void onKeyDown(unsigned char key, int x, int y) {
	(void)x; (void)y;

	if (key == 27) {
		if (gameState == RUNNING) gameState = PAUSED;
		else if (gameState == PAUSED) gameState = RUNNING;
	}

	if (key == ' ') spacebar = 1;

	if (key == 'q' || key == 'Q') exit(0);

	glutPostRedisplay();
}

void onKeyUp(unsigned char key, int x, int y) {
	(void)x; (void)y;
	if (key == ' ') spacebar = 0;
}

void onSpecialKeyDown(int key, int x, int y) {
	(void)x; (void)y;

	if (key == GLUT_KEY_F1) {
		startNewGame();
		glutPostRedisplay();
		return;
	}

	if (key == GLUT_KEY_LEFT)  leftDown = 1;
	if (key == GLUT_KEY_RIGHT) rightDown = 1;

	glutPostRedisplay();
}

void onSpecialKeyUp(int key, int x, int y) {
	(void)x; (void)y;

	if (key == GLUT_KEY_LEFT)  leftDown = 0;
	if (key == GLUT_KEY_RIGHT) rightDown = 0;
}

// ---------- Resize / Timer / Init ----------
void onResize(int w, int h) {
	winWidth = w;
	winHeight = h;

	glViewport(0, 0, w, h);
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	glOrtho(-w / 2.0, w / 2.0, -h / 2.0, h / 2.0, -1, 1);
	glMatrixMode(GL_MODELVIEW);
	glLoadIdentity();

	display();
}

#if TIMER_ON == 1
void onTimer(int v) {
	(void)v;
	glutTimerFunc(TIMER_PERIOD, onTimer, 0);

	if (gameState == RUNNING) {
		updateLayout();
		updateGame();
	}

	glutPostRedisplay();
}
#endif

void initGame() {
	srand((unsigned)time(0));

	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	updateLayout();
	resetRocket();
	resetShots();
	resetStars();
	gameState = STOPPED;
}

// ---------- main ----------
int main(int argc, char* argv[]) {
	glutInit(&argc, argv);
	glutInitDisplayMode(GLUT_RGB | GLUT_DOUBLE);
	glutInitWindowSize(WINDOW_WIDTH, WINDOW_HEIGHT);
	glutInitWindowPosition(200, 80);

	glutCreateWindow("CTIS164 HW2 - 2025-2026 FALL - YOUR_NAME_SURNAME");

	glutDisplayFunc(display);
	glutReshapeFunc(onResize);

	glutKeyboardFunc(onKeyDown);
	glutKeyboardUpFunc(onKeyUp);
	glutSpecialFunc(onSpecialKeyDown);
	glutSpecialUpFunc(onSpecialKeyUp);

#if TIMER_ON == 1
	glutTimerFunc(TIMER_PERIOD, onTimer, 0);
#endif

	initGame();
	glutMainLoop();
	return 0;
}