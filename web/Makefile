# Installationsseite zusammenstellen und lokal ansehen. Vorher: idf.py build
PORT ?= 8000

site:
	python3 manifest.py ../build _site

serve: site
	@echo "http://localhost:$(PORT)   (beenden mit Ctrl+C)"
	python3 -m http.server $(PORT) --bind 127.0.0.1 --directory _site

check:
	cd vendor && shasum -a 256 -c SHA256SUMS

.PHONY: site serve check
