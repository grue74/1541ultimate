; The SID and MUS player cartridges in one file, 8K each. They share most of their code, so together they pack better.
                * = $0000
                .binary 'target/sidcrt.bin'
                * = $2000
                .binary 'target/muscrt.bin'
