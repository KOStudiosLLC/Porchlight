// lz.c : IN OUT : packs a file in the form the console's own unpacker reads (type 0x10: groups of eight, twelve bits back, three to eighteen long), best parse
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int c, char **v) {
	FILE *f = fopen(v[1], "rb"); static unsigned char d[1 << 21], o[1 << 22]; int n = fread(d, 1, sizeof d, f), i, p, k; fclose(f); (void)c;
	int *cost = malloc((n + 1) * 4), *len = malloc((n + 1) * 4), *back = malloc((n + 1) * 4); cost[n] = 0;
	for (i = n - 1; i >= 0; i--) { int best = 0, at = 0; for (p = 2; p <= 4096 && p <= i; p++) { for (k = 0; k < 18 && i + k < n && d[i + k] == d[i + k - p]; k++) ; if (k > best) { best = k; at = p; if (k == 18) break; } }
		cost[i] = 9 + cost[i + 1]; len[i] = 1; for (k = 3; k <= best; k++) if (17 + cost[i + k] < cost[i]) { cost[i] = 17 + cost[i + k]; len[i] = k; back[i] = at; } }
	int w = 4; o[0] = 0x10; o[1] = n; o[2] = n >> 8; o[3] = n >> 16;
	for (i = 0; i < n;) { int flag = w++, b; o[flag] = 0; for (b = 0; b < 8 && i < n; b++) { if (len[i] > 1) { o[flag] |= 0x80 >> b; o[w++] = (len[i] - 3) << 4 | (back[i] - 1) >> 8; o[w++] = back[i] - 1; i += len[i]; } else o[w++] = d[i++]; } }
	while (w & 3) o[w++] = 0;
	f = fopen(v[2], "wb"); fwrite(o, 1, w, f); fclose(f); printf("%d -> %d\n", n, w); return 0;
}
