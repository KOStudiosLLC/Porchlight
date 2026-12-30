static struct { bool ours, was, theirs; } logoSkip;
static void introLogoChanged(int, int now) {
	if (ms().splashChosen || logoSkip.theirs || logoSkip.ours == (now != 0)) return;
	if (now) logoSkip.was = ms().dsiSplashAutoSkip;
	ms().dsiSplashAutoSkip = now ? true : logoSkip.was;
	logoSkip.ours = now != 0;
}
static void introSkipChanged(bool, bool) { logoSkip.theirs = true; }
