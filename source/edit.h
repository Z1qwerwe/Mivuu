// Textuu: der Text im Speicher, Zeilenumbruch, Rueckgaengig und Suche. Ohne 3DS-Teile, tests/edittest.c prueft das am PC.
#pragma once
#include <stdbool.h>
#include <stddef.h>

#define ED_MAX (256 * 1024) // groessere Dateien werden nicht geoeffnet
#define ED_STEPS 200
#define ED_BACK 32
#define ED_KEEP (1024 * 1024) // so viel darf Rueckgaengig hoechstens belegen
typedef float (*EdWidth)(unsigned cp);
typedef struct { int at, delLen, insLen; char *del, *ins; bool typed; } EdStep;
typedef struct {
	char *text;            // UTF-8, immer mit 0 am Ende
	int len, cap, cur, mark; // mark: anderes Ende der Auswahl, -1: keine
	bool crlf, bom, latin; // so stand es in der Datei, so wird es wieder gespeichert
	EdStep step[ED_STEPS];
	int steps, now, saved; // now: so viele Schritte sind gemacht; saved: Stand der Datei, -1: nicht mehr erreichbar
} Edit;
typedef enum { ED_OK, ED_BINARY, ED_BIG, ED_MEMORY } EdResult;

EdResult edLoad(Edit *e, const char *data, size_t n); // e ist leer oder wurde mit edFree geleert
char *edBytes(const Edit *e, size_t *n);              // Inhalt fuer die Datei, mit free freigeben. NULL: kein Speicher
void edFree(Edit *e);
bool edDirty(const Edit *e);
void edSaved(Edit *e);

int edPrev(const Edit *e, int i);  // ein Zeichen zurueck
int edNext(const Edit *e, int i);
unsigned edChar(const char *s, int *len);
int edPut(unsigned cp, char *to);  // schreibt UTF-8, liefert die Laenge
unsigned edUpper(unsigned cp);

bool edReplace(Edit *e, int at, int del, const char *ins, int n, bool typed); // jede Aenderung laeuft hier durch. false: zu gross oder kein Speicher
bool edInsert(Edit *e, const char *s, bool typed); // ersetzt die Auswahl
bool edErase(Edit *e, bool forward);               // Auswahl oder ein Zeichen
bool edUndo(Edit *e);
bool edRedo(Edit *e);
bool edRange(const Edit *e, int *from, int *to);   // Auswahl, false: keine

// Bildschirmzeilen: lange Zeilen werden am Leerzeichen umgebrochen
bool edRowNext(const Edit *e, int from, float max, EdWidth w, int *next); // false: das war die letzte
int edRowStart(const Edit *e, int at, float max, EdWidth w);
int edRowPrev(const Edit *e, int from, float max, EdWidth w);             // -1: es ist die erste
int edRowsBack(const Edit *e, int from, int n, float max, EdWidth w);     // n Zeilen weiter oben, hoechstens die erste. from ist ein Zeilenanfang, n bis ED_BACK
int edRowAt(const Edit *e, int from, float x, float max, EdWidth w);      // Zeichen, das in dieser Zeile bei x steht
float edRowX(const Edit *e, int from, int to, EdWidth w);

int edLine(const Edit *e, int at, int *col);       // beide ab 1
int edGoto(const Edit *e, int line);
int edFind(const Edit *e, const char *what, int from); // ab from, dann von vorn. Gross und klein ist egal. -1: gibt es nicht
int edReplaceAll(Edit *e, const char *what, const char *with); // Anzahl, -1: kein Platz. Ein Schritt fuer Rueckgaengig
