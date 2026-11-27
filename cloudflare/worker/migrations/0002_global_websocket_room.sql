UPDATE servers
SET address = 'online.drawattack.programsbyjosh.ca:443',
    host = 'online.drawattack.programsbyjosh.ca',
    port = 443,
    source = 'pbj-global'
WHERE source = 'pbj-global';

INSERT OR IGNORE INTO servers (address, host, port, source)
VALUES (
    'online.drawattack.programsbyjosh.ca:443',
    'online.drawattack.programsbyjosh.ca',
    443,
    'pbj-global'
);
