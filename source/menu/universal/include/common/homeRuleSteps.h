#pragma once
// The rule for saves (hoprule.h ruleCome and othersCome) in short steps, for a menu that rests on a game that waits: 32 KB of the save, or one name on the
// card, a call. After hoprule.h. It only ever says yes: where a step finds anything else, the whole question is asked at the start as ever, and that one gives the
// reason. (The loader and the hop ask all of it again themselves.)
struct RuleSteps {
	enum { More, Yes, No };
	const HopHead *h; const HopPaths *paths; const HopOthers *others;
	HopFile f; uint32_t cluster, left, at;
	void begin(const HopHead *head, const HopPaths *p, const HopOthers *o) { h = head; paths = p; others = o; at = 0; }
	int step() {
		fatHeld = 0;                                   // others use that page too
		ruleBad = false;
		const bool ok = some();
		if (!ok || ruleBad) return No;
		return at >= 4 + HOP_F_COUNT ? Yes : More;
	}
private:
	bool some() {
		HopEntry e;
		const bool save = h->save.cluster >= 2 && h->save.bytes;
		switch (at) {
		case 0:
			if (!volumeRead() || h->volume != volume) return false;
			at = save ? 1 : 3;
			if (!save) return noSaveThere(paths);
			f.cluster = h->save.cluster; f.bytes = h->save.bytes;
			f.chain[0] = f.bytes; f.chain[1] = 0x484F5046; f.sum[0] = f.bytes; f.sum[1] = 0x53415645;      // as fileStamp begins
			cluster = f.cluster; left = (f.bytes + 511) >> 9;
			return true;
		case 1:
			at = 2;
			return atPath(paths->save, &e) && sameWords(&e.cluster, &h->saveAt.cluster, 2);
		case 2: for (uint32_t read = 0; ;) {
			if (cluster < 2 || cluster >= RULE_END) return false;
			stamp(f.chain, &cluster, 1);
			uint32_t n = left < clusterSectors ? left : clusterSectors, s = sectorOf(cluster);
			left -= n; read += n;
			while (n) {
				const uint32_t k = n < RULE_READ ? n : RULE_READ;
				if (!look(s, rulePart, k << 9)) return false;
				stamp(f.sum, rulePart, k << 7);
				n -= k; s += k;
			}
			cluster = nextCluster(cluster);
			if (cluster < 2) return false;
			if (left) { if (read < 64) continue; return true; }
			cluster = cluster >= RULE_END ? RULE_END : cluster;
			stamp(f.chain, &cluster, 1);
			at = 3;
			return sameWords(f.chain, h->save.chain, 2) && sameWords(f.sum, h->save.sum, 2);
		}
		case 3:
			at = 4;
			if (!atPath(paths->game, &e) || !sameWords(&e.cluster, &h->romAt.cluster, 4)) return false;
			f.cluster = h->rom.cluster; f.bytes = h->rom.bytes;
			return fileStamp(&f, false) && sameWords(f.chain, h->rom.chain, 2);
		default: {
			const unsigned k = at++ - 4;
			HopOther t;
			return !h->other[k].cluster || (otherThere(&t, h->other[k].cluster, others->path[k]) && sameWords(&t.cluster, &h->other[k].cluster, 4));
		}
		}
	}
};
