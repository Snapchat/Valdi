package com.snap.valdi.store

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import com.snap.valdi.logger.Logger
import java.io.InputStream
import java.io.OutputStream
import java.security.AlgorithmParameters
import java.security.InvalidKeyException
import java.security.Key
import java.security.KeyStore
import java.security.KeyStoreSpi
import java.security.Provider
import java.security.SecureRandom
import java.security.Security
import java.security.cert.Certificate
import java.security.spec.AlgorithmParameterSpec
import java.util.Collections
import java.util.Date
import java.util.Enumeration
import javax.crypto.CipherSpi
import javax.crypto.SecretKey
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/**
 * COMPOSER-6539 / COMPOSER-5241: on some devices the AndroidKeyStore holds the "Valdi" key but every
 * operation on it fails (KeyMint MEMORY_ALLOCATION_FAILED), so `Cipher.init` in [Encryptor.encrypt]
 * throws `InvalidKeyException: Keystore operation failed` on every attempt. The exception used to
 * escape [KeychainUtils.getSecretKey] into JNI, which treats it as fatal.
 */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [28], manifest = Config.NONE)
class KeychainUtilsTest {

    private val provider = BrokenAndroidKeyStoreProvider()

    private val logger = object : Logger {
        override fun log(level: Int, message: String?) {}
        override fun log(level: Int, err: Throwable?, message: String?) {}
    }

    @Before
    fun setUp() {
        Security.insertProviderAt(provider, 1)
    }

    @After
    fun tearDown() {
        Security.removeProvider(provider.name)
    }

    @Test
    fun getSecretKeyReturnsNonPersistedKeyWhenKeystoreKeyIsUnusable() {
        val context = ApplicationProvider.getApplicationContext<Context>()

        val key = KeychainUtils(context, false, logger).getSecretKey()

        // AndroidKeychain::getSecretKey copies exactly an AES-128 key.
        assertEquals(16, key.size)
        assertNull(
            context.getSharedPreferences("ValdiKeychain", Context.MODE_PRIVATE).getString("__PRIVATE_KEY__", null)
        )
    }

    @Test
    fun setDoesNotOverwriteStoredValuesWhenUsingNonPersistedKey() {
        val context = ApplicationProvider.getApplicationContext<Context>()
        val prefs = context.getSharedPreferences("ValdiKeychain", Context.MODE_PRIVATE)
        prefs.edit().putString("item.EncryptedDiskCacheKey", "stored").commit()
        val keychain = KeychainUtils(context, false, logger)
        keychain.getSecretKey()

        val error = keychain.set("EncryptedDiskCacheKey", "written-with-in-memory-key")

        assertNotNull(error)
        assertEquals("stored", prefs.getString("item.EncryptedDiskCacheKey", null))
    }

    /** Stands in for an AndroidKeyStore key: its material never leaves the keystore. */
    private object KeystoreBackedKey : SecretKey {
        override fun getAlgorithm(): String = "AES"
        override fun getFormat(): String? = null
        override fun getEncoded(): ByteArray? = null
    }

    private class BrokenAndroidKeyStoreProvider :
        Provider("AndroidKeyStore", 1.0, "AndroidKeyStore whose key fails every operation") {
        init {
            putService(object : Service(this, "KeyStore", "AndroidKeyStore", BrokenKeyStoreSpi::class.java.name, null, null) {
                override fun newInstance(constructorParameter: Any?): Any = BrokenKeyStoreSpi()
            })
            putService(object : Service(
                this,
                "Cipher",
                "AES/GCM/NoPadding",
                BrokenCipherSpi::class.java.name,
                null,
                mapOf("SupportedKeyClasses" to KeystoreBackedKey::class.java.name),
            ) {
                override fun newInstance(constructorParameter: Any?): Any = BrokenCipherSpi()
            })
        }
    }

    private class BrokenKeyStoreSpi : KeyStoreSpi() {
        override fun engineLoad(stream: InputStream?, password: CharArray?) {}
        override fun engineStore(stream: OutputStream?, password: CharArray?) {}
        override fun engineGetEntry(alias: String, protParam: KeyStore.ProtectionParameter?): KeyStore.Entry? =
            if (alias == ALIAS) KeyStore.SecretKeyEntry(KeystoreBackedKey) else null
        override fun engineGetKey(alias: String, password: CharArray?): Key? =
            if (alias == ALIAS) KeystoreBackedKey else null
        override fun engineContainsAlias(alias: String): Boolean = alias == ALIAS
        override fun engineIsKeyEntry(alias: String): Boolean = alias == ALIAS
        override fun engineIsCertificateEntry(alias: String): Boolean = false
        override fun engineAliases(): Enumeration<String> = Collections.enumeration(listOf(ALIAS))
        override fun engineSize(): Int = 1
        override fun engineGetCertificate(alias: String): Certificate? = null
        override fun engineGetCertificateChain(alias: String): Array<Certificate>? = null
        override fun engineGetCertificateAlias(cert: Certificate): String? = null
        override fun engineGetCreationDate(alias: String): Date? = null
        override fun engineSetKeyEntry(alias: String, key: Key, password: CharArray?, chain: Array<out Certificate>?) =
            throw UnsupportedOperationException()
        override fun engineSetKeyEntry(alias: String, key: ByteArray, chain: Array<out Certificate>?) =
            throw UnsupportedOperationException()
        override fun engineSetCertificateEntry(alias: String, cert: Certificate) = throw UnsupportedOperationException()
        override fun engineDeleteEntry(alias: String) = throw UnsupportedOperationException()
    }

    /** Fails like AndroidKeyStoreCipherSpiBase when KeyMint cannot begin the operation. */
    private class BrokenCipherSpi : CipherSpi() {
        override fun engineInit(opmode: Int, key: Key, random: SecureRandom?) =
            throw InvalidKeyException("Keystore operation failed")
        override fun engineInit(opmode: Int, key: Key, params: AlgorithmParameterSpec?, random: SecureRandom?) =
            throw InvalidKeyException("Keystore operation failed")
        override fun engineInit(opmode: Int, key: Key, params: AlgorithmParameters?, random: SecureRandom?) =
            throw InvalidKeyException("Keystore operation failed")
        override fun engineSetMode(mode: String?) {}
        override fun engineSetPadding(padding: String?) {}
        override fun engineGetBlockSize(): Int = 16
        override fun engineGetOutputSize(inputLen: Int): Int = throw UnsupportedOperationException()
        override fun engineGetIV(): ByteArray? = null
        override fun engineGetParameters(): AlgorithmParameters? = null
        override fun engineUpdate(input: ByteArray?, inputOffset: Int, inputLen: Int): ByteArray =
            throw UnsupportedOperationException()
        override fun engineUpdate(
            input: ByteArray?,
            inputOffset: Int,
            inputLen: Int,
            output: ByteArray?,
            outputOffset: Int,
        ): Int = throw UnsupportedOperationException()
        override fun engineDoFinal(input: ByteArray?, inputOffset: Int, inputLen: Int): ByteArray =
            throw UnsupportedOperationException()
        override fun engineDoFinal(
            input: ByteArray?,
            inputOffset: Int,
            inputLen: Int,
            output: ByteArray?,
            outputOffset: Int,
        ): Int = throw UnsupportedOperationException()
    }

    private companion object {
        const val ALIAS = "Valdi"
    }
}
