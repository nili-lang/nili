#!/bin/sh
# the nili compiler is written in nili, so building it takes a nili that already runs. this fetches the released
# one named here into build/boot and checks its sha256.
# every release moves this one to it
version=0.8.2
name=nili-v$version
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) base=$name-linux-x86_64; file=$base.tar.gz; sum=0a2d33dab7d1bdca895bf8f6d67687a732765d873042bab7e5b5c196782a6aff ;;
    Linux-aarch64) base=$name-linux-arm64; file=$base.tar.gz; sum=f557a5f1103ab6504612b34f61d0bf29b93185f746e8509e91d9c01328aa7d0c ;;
    Darwin-arm64) base=$name-macos-arm64; file=$base.tar.gz; sum=048f837f1801e1260f76838d42d0bc1b107c13e49c1c18cd1712db1cf03e8373 ;;
    *_NT-*-x86_64) base=$name-windows-x86_64; file=$base.zip; sum=ca11d0a2c8065c4d770748d3548b5823070c8a83d25f32b8ffce49bc29ac7986 ;;
    *)
        echo "there is no nili $version release for this system to start from. build one from the v0.3.0 tag, which" >&2
        echo "still has a compiler in c, build each tag after it with the one before up to v$version, and pass it:" >&2
        echo "make NILI=/path/to/nili" >&2
        exit 1 ;;
esac

dir=build/boot
mkdir -p $dir
curl -fsSL --retry 3 -o "$dir/$file" "https://github.com/nili-lang/nili/releases/download/v$version/$file" || {
    echo "cannot download $file. with a nili at hand: make NILI=/path/to/nili" >&2
    exit 1
}
if command -v sha256sum > /dev/null; then
    got=$(sha256sum < "$dir/$file")
else
    got=$(shasum -a 256 < "$dir/$file")
fi
if [ "${got%% *}" != "$sum" ]; then
    echo "$file is not the file that was released, its sha256 is ${got%% *}" >&2
    rm "$dir/$file"
    exit 1
fi
case $file in
    *.zip) unzip -qo "$dir/$file" -d $dir ;;
    *) tar xzf "$dir/$file" -C $dir ;;
esac
mv -f "$dir/$base"/nili* $dir/
