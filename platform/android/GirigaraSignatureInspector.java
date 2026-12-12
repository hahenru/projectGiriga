package com.hahenru.girigara;

import android.content.Context;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.content.pm.SigningInfo;
import android.util.Log;

import java.io.ByteArrayInputStream;
import java.security.MessageDigest;
import java.security.PublicKey;
import java.security.cert.CertificateFactory;
import java.security.cert.X509Certificate;
import java.security.interfaces.DSAPublicKey;
import java.security.interfaces.ECPublicKey;
import java.security.interfaces.RSAPublicKey;
import java.text.SimpleDateFormat;
import java.util.Locale;
import java.util.TimeZone;

import javax.security.auth.x500.X500Principal;

/**
 * 透過 Android 官方 PackageManager API 取得目前 App 的簽章憑證詳細資訊。
 * 輸出為與 C++ ApkSignatureInspector 完全對齊的 key=value 格式。
 */
final class GirigaraSignatureInspector {

    private static final String TAG = "GirigaraSigJava";

    private GirigaraSignatureInspector() {}

    static String inspect(Context context) {
        if (context == null) return "";
        try {
            PackageManager pm = context.getPackageManager();
            PackageInfo pkgInfo = pm.getPackageInfo(
                    context.getPackageName(),
                    PackageManager.PackageInfoFlags.of(PackageManager.GET_SIGNING_CERTIFICATES));
            if (pkgInfo == null || pkgInfo.signingInfo == null) {
                return "error=signingInfo_null\n";
            }

            SigningInfo signingInfo = pkgInfo.signingInfo;
            Signature[] signatures = signingInfo.hasMultipleSigners()
                    ? signingInfo.getApkContentsSigners()
                    : signingInfo.getSigningCertificateHistory();
            if (signatures == null || signatures.length == 0) {
                return "error=no_signatures\n";
            }

            // 取最新（目前生效）簽章憑證
            byte[] derBytes = signatures[signatures.length - 1].toByteArray();
            CertificateFactory cf = CertificateFactory.getInstance("X.509");
            X509Certificate cert = (X509Certificate) cf.generateCertificate(new ByteArrayInputStream(derBytes));

            String subjectDn = cert.getSubjectX500Principal().getName(X500Principal.RFC2253);
            String issuerDn = cert.getIssuerX500Principal().getName(X500Principal.RFC2253);
            String fingerprint = sha256ColonHex(derBytes);
            String keyAndAlg = formatPublicKeyAndAlgorithm(cert);
            String validity = formatValidityUtc(cert);
            String versionAndSerial = "v" + cert.getVersion() + " / "
                    + cert.getSerialNumber().toString(16).toUpperCase(Locale.US);
            String rawBytes = "(" + derBytes.length + " bytes) " + toUpperHex(derBytes);
            String lineageChain = buildLineageChain(cf, signingInfo);

            StringBuilder sb = new StringBuilder(derBytes.length * 2 + 512);
            sb.append("available=1\n");
            sb.append("subject=").append(sanitize(subjectDn)).append('\n');
            sb.append("issuer=").append(sanitize(issuerDn)).append('\n');
            sb.append("fingerprint=").append(sanitize(fingerprint)).append('\n');
            sb.append("key_alg=").append(sanitize(keyAndAlg)).append('\n');
            sb.append("validity=").append(sanitize(validity)).append('\n');
            sb.append("version_serial=").append(sanitize(versionAndSerial)).append('\n');
            sb.append("raw_bytes=").append(sanitize(rawBytes)).append('\n');
            if (!lineageChain.isEmpty()) {
                sb.append("lineage_chain=").append(sanitize(lineageChain)).append('\n');
            }
            return sb.toString();
        } catch (Exception e) {
            Log.w(TAG, "透過 Android API 讀取簽章失敗: " + e.getMessage());
            return "error=" + sanitize(e.getMessage()) + "\n";
        }
    }

    private static String buildLineageChain(CertificateFactory cf, SigningInfo signingInfo) throws Exception {
        if (signingInfo == null || signingInfo.hasMultipleSigners() || !signingInfo.hasPastSigningCertificates()) {
            return "";
        }
        Signature[] history = signingInfo.getSigningCertificateHistory();
        if (history == null || history.length < 2) {
            return "";
        }
        StringBuilder sb = new StringBuilder(history.length * 160);
        for (int i = 0; i < history.length; ++i) {
            if (i > 0) sb.append(" -> ");
            byte[] der = history[i].toByteArray();
            X509Certificate c = (X509Certificate) cf.generateCertificate(new ByteArrayInputStream(der));
            String dn = c.getSubjectX500Principal().getName(X500Principal.RFC2253);
            String fp = sha256ColonHex(der);
            sb.append("[#").append(i + 1).append("] ").append(dn).append(" (").append(fp).append(')');
        }
        return sb.toString();
    }

    private static String formatPublicKeyAndAlgorithm(X509Certificate cert) {
        PublicKey pub = cert.getPublicKey();
        String keyAlg = pub != null && pub.getAlgorithm() != null ? pub.getAlgorithm() : "Unknown";
        int keyBits = resolveKeyBitLength(pub);
        String sigAlg = cert.getSigAlgName() != null ? cert.getSigAlgName() : "Unknown";
        if (keyBits > 0) {
            return keyAlg + " (" + keyBits + "-bit) / " + sigAlg;
        }
        return keyAlg + " / " + sigAlg;
    }

    private static int resolveKeyBitLength(PublicKey pub) {
        if (pub instanceof RSAPublicKey) {
            return ((RSAPublicKey) pub).getModulus().bitLength();
        }
        if (pub instanceof ECPublicKey) {
            ECPublicKey ec = (ECPublicKey) pub;
            if (ec.getParams() != null && ec.getParams().getOrder() != null) {
                return ec.getParams().getOrder().bitLength();
            }
        }
        if (pub instanceof DSAPublicKey) {
            DSAPublicKey dsa = (DSAPublicKey) pub;
            if (dsa.getParams() != null && dsa.getParams().getP() != null) {
                return dsa.getParams().getP().bitLength();
            }
        }
        return 0;
    }

    private static String formatValidityUtc(X509Certificate cert) {
        SimpleDateFormat fmt = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss 'UTC'", Locale.US);
        fmt.setTimeZone(TimeZone.getTimeZone("UTC"));
        String notBefore = cert.getNotBefore() != null ? fmt.format(cert.getNotBefore()) : "";
        String notAfter = cert.getNotAfter() != null ? fmt.format(cert.getNotAfter()) : "";
        return notBefore + " ~ " + notAfter;
    }

    private static String sha256ColonHex(byte[] data) throws Exception {
        MessageDigest md = MessageDigest.getInstance("SHA-256");
        byte[] digest = md.digest(data);
        StringBuilder sb = new StringBuilder(digest.length * 3);
        for (int i = 0; i < digest.length; ++i) {
            if (i > 0) sb.append(':');
            int v = digest[i] & 0xFF;
            sb.append(HEX_CHARS[v >>> 4]);
            sb.append(HEX_CHARS[v & 0x0F]);
        }
        return sb.toString();
    }

    private static String toUpperHex(byte[] data) {
        StringBuilder sb = new StringBuilder(data.length * 2);
        for (byte b : data) {
            int v = b & 0xFF;
            sb.append(HEX_CHARS[v >>> 4]);
            sb.append(HEX_CHARS[v & 0x0F]);
        }
        return sb.toString();
    }

    private static String sanitize(String s) {
        if (s == null) return "";
        return s.replace('\r', ' ').replace('\n', ' ');
    }

    private static final char[] HEX_CHARS = "0123456789ABCDEF".toCharArray();
}
