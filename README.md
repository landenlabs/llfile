<table border="0">
  <tr>
    <td>
      <!-- VERSION -->v6.05.25<br>
      <!-- DATE -->24-May-2026<br>
      Windows<br>
      <a href="https://landenlabs.com">Home</a>
    </td>
    <td>
      <a href="https://landenlabs.com">
        <img src="screens/landen_labs_300.webp" width="300" alt="LanDen Labs">
      </a>
    </td>
  </tr>
</table>

Visit home website

[https://landenlabs.com](https://landenlabs.com)


## Introduction
Windows versatile file and directory utility

See details at http://landenlabs.com/console/llfile/llfile.html


The following are OLD screen shots 

![http://landenlabs.com/console/llfile/llfile-help.png](http://landenlabs.com/console/llfile/llfile-help.png)

![http://landenlabs.com/console/llfile/ld-color-softlink.png](http://landenlabs.com/console/llfile/ld-color-softlink.png)

![http://landenlabs.com/console/llfile/ld-attributebits.png](http://landenlabs.com/console/llfile/ld-attributebits.png)

![http://landenlabs.com/console/llfile/cmp-help.png](http://landenlabs.com/console/llfile/cmp-help.png)

![http://landenlabs.com/console/llfile/le-help.png](http://landenlabs.com/console/llfile/le-help.png)

![http://landenlabs.com/console/llfile/lg-help.png](http://landenlabs.com/console/llfile/lg-help.png)

### Install on Windows (signed release)

Download `llfile-<version>-x64.zip` from the [release](https://github.com/landenlabs/llfile/releases),
unblock it, extract it, and run `powershell -ExecutionPolicy Bypass -File .\install-msix.ps1`.
`llfile.exe` and its MSIX package are signed with a self-signed `CN=LanDen Labs` certificate, which
the script trusts with one UAC prompt. The package puts the `llfile` command on your PATH.
`uninstall-msix.ps1` removes it again. See [how-to-install.md](how-to-install.md);
`scripts\build-dist.ps1` builds the signed zip locally.

### Privacy

llfile does not collect, store, or transmit any personal data and makes no network connections.
See the [Privacy Policy](https://landenlabs.github.io/llfile/privacy.html)
(source: [docs/privacy.html](docs/privacy.html)).

To publish it with GitHub Pages: repository **Settings → Pages → Build and deployment**,
set Source to **Deploy from a branch**, Branch to `main`, folder `/docs`, then Save.
