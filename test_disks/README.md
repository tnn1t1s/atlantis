# Atlantis Legacy Akai Disk Validation Corpus

This directory defines a reproducible, pinned validation corpus of real legacy **Akai S900 and S950** floppy disk images (`.AKAI`, `.img`, and `.HFE`) used to verify Atlantis's filesystem parser (`Plugin/Source/S950/Disk.cpp`), HFE flux decoder (`Hfe.cpp`), keygroup/program builder, and audio renderer.

Binary disk images are stored locally in `test_disks/images/` (which is gitignored and never committed to the repository). The canonical manifest and SHA-256 checksums are tracked in [`inventory.json`](inventory.json).

## Validation Summary

| Metric | Result |
|---|---|
| Total Disks Validated | **86** (86 PASS / 0 FAIL) |
| Total Programs Parsed | **362** |
| Total Keygroups Parsed | **1,902** |
| Total Samples Decoded | **1,243** |
| Audible Program Renders (RMS > 0.001) | **84 / 84** disks containing programs |

## Corpus Sources

1. **Akai PSL9000 Factory Library — Double Density (800K `.AKAI`)**
   - Source: Rutger Verberkmoes Archive (`https://rutgerverberkmoes.com/wp-content/uploads/Akai-PSL9000-Factory-Library-DD.zip`)
   - Local folder: `test_disks/images/psl9000_dd/`
2. **Akai PSL9000 Factory Library — High Density (1600K `.AKAI`)**
   - Source: Rutger Verberkmoes Archive (`https://rutgerverberkmoes.com/wp-content/uploads/Akai-PSL9000-Factory-Library-HD.zip`)
   - Local folder: `test_disks/images/psl9000_hd/`
3. **Polynominal Sound Club Community S900 Disks (`808.img`, `sk1.img`)**
   - Source: Internet Archive Wayback snapshots of Polynominal's Akai S900 free samples (`808.zip`, `sk1.zip`)
   - Local folder: `test_disks/images/polynominal/`
4. **Gotek HxC Blank Formatted DD Reference (`DSKA0000.HFE`)**
   - Source: Internet Archive `GOTEK_HxC_AKAI_S900_USB_Dump`
   - Local file: `test_disks/images/DSKA0000.HFE`

## Reproducing the Local Corpus

Run from the repository root to re-populate `test_disks/images/` with the exact pinned archives:

```bash
mkdir -p test_disks/images/psl9000_dd test_disks/images/psl9000_hd test_disks/images/polynominal
cd test_disks/images

curl -fSL "https://rutgerverberkmoes.com/wp-content/uploads/Akai-PSL9000-Factory-Library-DD.zip" -o psl9000_dd.zip
unzip -o -q psl9000_dd.zip -d psl9000_dd && rm -f psl9000_dd.zip

curl -fSL "https://rutgerverberkmoes.com/wp-content/uploads/Akai-PSL9000-Factory-Library-HD.zip" -o psl9000_hd.zip
unzip -o -q psl9000_hd.zip -d psl9000_hd && rm -f psl9000_hd.zip

curl -fSL "https://web.archive.org/web/20180310074024id_/http://www.polynominal.com/site/studio/gear/sampler/akai_s900/808.zip" -o 808.zip
unzip -o -q 808.zip -d polynominal && rm -f 808.zip

curl -fSL "https://web.archive.org/web/20180310074023id_/http://www.polynominal.com/site/studio/gear/sampler/akai_s900/sk1.zip" -o sk1.zip
unzip -o -q sk1.zip -d polynominal && rm -f sk1.zip

curl -fSL "https://archive.org/download/GOTEK_HxC_AKAI_S900_USB_Dump/DSKA0000.HFE" -o DSKA0000.HFE
```

## Inspecting or Exporting Any Disk

```bash
./Headless/s950_disk_inspect test_disks/images/polynominal/808.img \
  --export-ir /tmp/808_s950.json \
  --render /tmp/808_audition.wav
```

You can also load any `.AKAI`, `.img`, or `.HFE` image directly inside the Atlantis AU/VST3/Standalone plugin by clicking the **Floppy Disk Drive** slot on the front panel.
