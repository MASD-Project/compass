SELECT DISTINCT l.target_id, t.org_id, t.visible
FROM corpus.link l
JOIN LATERAL (
    SELECT d.org_id, (true) AS visible
    FROM corpus.placement p
    JOIN corpus.document d ON d.hash = p.hash
    WHERE p.environment = :env::bigint AND d.org_id IS NOT NULL
      AND (d.org_id = l.target_id OR EXISTS (
          SELECT 1 FROM corpus.heading h
          WHERE h.hash = d.hash AND h.org_id = l.target_id))
    ORDER BY p.path LIMIT 1) t ON true
WHERE l.hash = decode(:'hash', 'hex') AND l.target_id IS NOT NULL
