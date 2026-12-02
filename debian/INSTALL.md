# Installation Debian/Ubuntu

Voir le guide principal : [docs/LINUX_INSTALL.md](../docs/LINUX_INSTALL.md).

## Résumé

```bash
# Build package
dpkg-buildpackage -us -uc -b

# Install
sudo dpkg -i ../vpinball_*.deb ../vpinball-common_*.deb
sudo apt-get install -f

# Run
vpinball -v
vpinball -Play /path/to/table.vpx
```

Base package only. Plugins are deferred.
