WITH target AS (
    SELECT DISTINCT l.target_id FROM corpus.link l
    WHERE l.hash = decode(:'hash', 'hex') AND l.target_id IS NOT NULL),
holder AS (
    SELECT t.target_id, d.hash FROM target t
    JOIN corpus.document d ON d.org_id = t.target_id
    UNION
    SELECT t.target_id, h.hash FROM target t
    JOIN corpus.heading h ON h.org_id = t.target_id)
SELECT DISTINCT ON (ho.target_id) ho.target_id, d.org_id, (true)
FROM holder ho
JOIN corpus.document d ON d.hash = ho.hash AND d.org_id IS NOT NULL
JOIN corpus.placement p ON p.hash = d.hash AND p.environment = :env::bigint
ORDER BY ho.target_id, p.path
