set -eu
R=$1
c(){ chroot "$R" "$@"; }
echo 'ko_KR.UTF-8 UTF-8' > $R/etc/locale.gen; echo 'en_US.UTF-8 UTF-8' >> $R/etc/locale.gen
c locale-gen
ln -sf /usr/share/zoneinfo/Asia/Seoul $R/etc/localtime; echo Asia/Seoul > $R/etc/timezone
c systemd-sysusers
c chown -R fastrpc:fastrpc /var/lib/hexagonrpcd
c useradd -m -s /bin/bash -G sudo,video,render,input,audio,netdev pad
c usermod -p "$(cat $R/root/.pwhash)" pad; rm $R/root/.pwhash
c usermod -L root
# 우분투가 더 새 mutter를 내면 그쪽을 두고 알린다
if c dpkg --compare-versions "$(c dpkg-query -W -f '${Version}' libmutter-18-0)" lt 50.1-0ubuntu2.6+pad1; then
	c sh -c 'dpkg -i /root/mutter-debs/*.deb'
else echo 'PAD-WARN: mutter가 고친 것보다 새 버전이라 설치하지 않음. 터치 수정이 들어 있는지 확인할 것'; fi
rm -rf $R/root/mutter-debs
# 바탕화면 아이콘: 우분투 확장의 사본에 길게 누르기를 더한다
c sh -ec 'E=ding@rastersoft.com; D=/usr/local/share/gnome-shell/extensions; mkdir -p $D; cp -r /usr/share/gnome-shell/extensions/$E $D/; cd $D; patch -p1 < /root/ding-long-press.patch; rm /root/ding-long-press.patch' || { echo 'PAD-WARN: ding patch does not apply, using the Ubuntu version'; rm -rf $R/usr/local/share/gnome-shell/extensions/ding@rastersoft.com $R/root/ding-long-press.patch; }
c dconf update
c systemd-hwdb update
c systemctl enable tb-sshkeys NetworkManager ssh systemd-resolved chrony serial-getty@ttyGS0.service
c systemctl --global enable tb-powerkey.service pad-charge-notify.service pad-camera-rotation.service filter-chain.service
c systemctl set-default graphical.target
c systemctl enable pad-charge-limit.service pad-resume.service pad-setup.service pad-tablet-mode.service
c systemctl mask fwupd.service fwupd-refresh.service fwupd-refresh.timer
# 내부 저장소(/etc/fstab)를 붙일 자리. 붙지 않으면 SD에 있는 것을 그대로 쓴다
mkdir -p $R/mnt/data $R/data $R/opt $R/var/lib/flatpak
for d in .local/share/flatpak .var/app; do mkdir -p $R/home/pad/$d; done
c chown -R pad:pad /data /home/pad
c systemctl mask hibernate.target hybrid-sleep.target suspend-then-hibernate.target
for k in $(ls $R/usr/lib/modules); do c depmod $k; done
c ldconfig
ln -sf ../run/systemd/resolve/stub-resolv.conf $R/etc/resolv.conf
rm -f $R/etc/ssh/ssh_host_*; : > $R/etc/machine-id
